#include <string>
#include <iostream>
#include <algorithm>
#include <fstream>
#include <filesystem>
#include "ftpSession.h"
#include "ftpDirectoryAccount.h"
using namespace std;
namespace fs = filesystem;

ftpSession::ftpSession(TcpSocket& slave, ServerConfig* conf) : Session(slave, conf) {
    currentUserRoot = "";
    dataMaster = nullptr;
    isPasvMode = false;
    val = new ftpSessionVal();
    val->status = STATUS_INIT;
    val->username = "";
    string welMesg = "220 FTP Server ready\r\n";
    slave.send(welMesg.c_str(),(int)welMesg.length());
}

ftpSession::~ftpSession() {
    delete val;
    if(dataMaster != nullptr){
        dataMaster->close();
        delete dataMaster;
        dataMaster = nullptr;
    }
}

void ftpSession::reset() {
    val->status = STATUS_INIT;
    val->username = "";
}

void ftpSession::doUnknown(string cmd_argv[], int cmd_argc) {
    string mesg = "500 Unknown command\r\n";
    slave.send(mesg.c_str(),(int)mesg.length());
}

void ftpSession::doUser(string cmd_argv[], int cmd_argc) {
    if(cmd_argc < 2){
        string mesg = "501 Syntax error\r\n";
        slave.send(mesg.c_str(),(int)mesg.length());
        return;
    }
    if(val->status == STATUS_LOGGEDIN){
        string mesg = "530 Already logged in\r\n";
        slave.send(mesg.c_str(),(int)mesg.length());
        return;
    }
    string username = cmd_argv[1];
    
    if(conf == nullptr || !conf->isValidUser(username)){
        string mesg = "530 User not found\r\n";
        slave.send(mesg.c_str(),(int)mesg.length());
        return;
    }
    val->username = username;
    cout << "[AUTH] USER " << username << endl;
    string mesg = "331 Username okay\r\n";
    slave.send(mesg.c_str(), (int)mesg.length());
}

void ftpSession::doPass(string cmd_argv[], int cmd_argc){
    cout<<"[AUTH] PASS ******" << endl;
    if(cmd_argc < 2){
        string mesg = "501 Syntax error\r\n";
        slave.send(mesg.c_str(),(int)mesg.length());
        return;
    }
    string password = cmd_argv[1];
    if(conf == nullptr ||!conf->authenticate(val->username,password)){
        val->status = STATUS_INIT;
        val->username = "";
        val->password = "";
        string mesg = "530 Login incorrect\r\n";
        slave.send(mesg.c_str(),(int)mesg.length());
        return;
    }
    val->status = STATUS_LOGGEDIN;
    this->currentUserRoot = ftpDirectoryAccount::initUserDirectory(val->username);
    string mesg = "230 Login successful\r\n";
    slave.send(mesg.c_str(),(int)mesg.length());
}

void ftpSession::doPasv(string cmd_argv[], int cmd_argc){
    if(val->status != STATUS_LOGGEDIN){
        string mesg = "530 Please login first\r\n";
        slave.send(mesg.c_str(), (int)mesg.length());
        return;
    }

    if (dataMaster != nullptr) {
        dataMaster->close();
        delete dataMaster;
        dataMaster = nullptr;
    }

    try{
        dataMaster = new TcpServerSocket();
        dataMaster->setListen(0);
        unsigned short dataPort = dataMaster->getLocalPort();
        int p1 = dataPort / 256;
        int p2 = dataPort % 256;
        string ip = slave.getLocalAddress();
        replace(ip.begin(), ip.end(), '.', ',');
        string mesg = "227 Entering Passive Mode (" + ip + "," + to_string(p1) + "," + to_string(p2) + ")\r\n";
        cout<<endl;
        cout<<"PASV "<<mesg;
        isPasvMode = true;
        slave.send(mesg.c_str(), (int)mesg.length());
    }catch (SocketException& e) {
        cerr << "[ERROR] doPasv: " << e.what() << endl;
        isPasvMode = false;
        string mesg = "425 Can't open passive connection\r\n";
        slave.send(mesg.c_str(), (int)mesg.length());
    }
}

    void ftpSession::doList(string cmd_argv[], int cmd_argc){
            if (val->status != STATUS_LOGGEDIN) {
        string mesg = "530 Please login first\r\n";
        slave.send(mesg.c_str(), (int)mesg.length());
        return;
    }
    if (!isPasvMode || dataMaster == nullptr) {
        string mesg = "425 Use PASV first\r\n";
        slave.send(mesg.c_str(), (int)mesg.length());
        return;
    }

    try {
        string msg150 = "150 Opening data connection\r\n";
        slave.send(msg150.c_str(), (int)msg150.length());

        TcpSocket dataSlave = dataMaster->accept();
        cout << "[LIST] Data connection established"<< endl;

        string dirList = ftpDirectoryAccount::getDirectoryList(this->currentUserRoot);
        if (!dirList.empty()) {
            dataSlave.send(dirList.c_str(), (int)dirList.length());
        }

        dataSlave.close();
        dataMaster->close();
        delete dataMaster;
        dataMaster = nullptr;
        isPasvMode = false;

        string msg226 = "226 Transfer complete\r\n";
        slave.send(msg226.c_str(), (int)msg226.length());
        cout << "[LIST] 226 Transfer complete" << endl;
    } catch (SocketException& e) {
        cerr << "[ERROR] doList: " << e.what() << endl;
        string msg426 = "426 Connection closed; transfer aborted\r\n";
        slave.send(msg426.c_str(), (int)msg426.length());
    }
    }

void ftpSession::doType(string cmd_argv[], int cmd_argc){
    if(val->status != STATUS_LOGGEDIN){
        string mesg = "530 Please login first\r\n";
        slave.send(mesg.c_str(), (int)mesg.length());
        return;
    }
    if(cmd_argc < 2){
        string mesg ="501 Syntax error\r\n";
        slave.send(mesg.c_str(),(int)mesg.length());
        return;
    }
    string mode = cmd_argv[1];
    if(mode == "I"){
        string mesg ="200 Type set to I\r\n";
        slave.send(mesg.c_str(), (int)mesg.length());
    }
    else{
        string mesg = "504 Command not implemented\r\n";
        slave.send(mesg.c_str(),(int)mesg.length());
    }
}

static fs::path resolveUniquePath(const fs::path& candidate){
    if(!fs::exists(candidate)) return candidate;
    fs::path parent = candidate.parent_path();
    string stem = candidate.stem().string(); //lấy tên
    string ext = candidate.extension().string(); //lấy đuôi, remain "."
    int idx =1;
    while(true){
        string nextName = stem + "(" + to_string(idx) + ")" + ext;
        fs::path nextPath = parent / nextName;
        if(!fs::exists(nextPath)){
            return nextPath;
        }
        idx++;
    }
}

void ftpSession::doStor(string cmd_argv[], int cmd_argc){
    if(val->status != STATUS_LOGGEDIN){
        string mesg = "530 Please login first\r\n";
        slave.send(mesg.c_str(), (int)mesg.length());
        return;
    }
    if (!isPasvMode || dataMaster == nullptr) {
        string mesg = "425 Use PASV first\r\n";
        slave.send(mesg.c_str(), (int)mesg.length());
        return;
    }
    if(cmd_argc < 2 || cmd_argv[1].empty()){
        string mesg = "501 Missing file name\r\n";
        slave.send(mesg.c_str(), (int)mesg.length());
        if(dataMaster != nullptr){
            dataMaster->close();
            delete dataMaster;
            dataMaster = nullptr;
        }
        isPasvMode = false;
        return;
    }
    string remotePath;
    for(int i = 1; i< cmd_argc; i++){
        if(i>1) remotePath += " ";
        remotePath += cmd_argv[i];
    }
    if(!ftpDirectoryAccount::isSafePath(remotePath)){
        string mesg = "550 Invalid path\r\n";
        slave.send(mesg.c_str(), (int)mesg.length());
        return;
    }
    while(!remotePath.empty() && remotePath.front()=='/'){
        remotePath.erase(remotePath.begin());
    }
    fs::path rootPath = fs::weakly_canonical(fs::path(this->currentUserRoot));
    fs::path targetPath = fs::weakly_canonical(rootPath / fs::u8path(remotePath));

    auto rootStr = rootPath.string();
    auto targetStr = targetPath.string();
    if(targetStr.rfind(rootStr, 0) != 0){
        if(dataMaster != nullptr){
            dataMaster->close();
            delete dataMaster;
            dataMaster = nullptr;
        }
        isPasvMode = false;
        string mesg ="550 Access denied\r\n";
        slave.send(mesg.c_str(), (int)mesg.length());
        return;
    }
    if(fs::exists(targetPath) &&  fs::is_directory(targetPath)){
        if(dataMaster != nullptr){
            dataMaster->close();
            delete dataMaster;
            dataMaster = nullptr;
        }
        isPasvMode = false;
        string mesg = "550 Target path is a directory\r\n";
        slave.send(mesg.c_str(), (int)mesg.length());
        return;
    }
    fs::path finalPath = resolveUniquePath(targetPath);
    if(finalPath.filename().empty()){
        if(dataMaster!= nullptr){
            dataMaster->close();
            delete dataMaster;
            dataMaster=nullptr;
        }
        isPasvMode = false;
        string mesg = "550 Invalid file path\r\n";
        slave.send(mesg.c_str(), (int)mesg.length());
        return;
    }
    try{
        if(finalPath.has_parent_path()) fs::create_directories(finalPath.parent_path());
    
    ofstream outFile(finalPath, ios::binary);
    if(!outFile.is_open()){
        if(dataMaster!= nullptr){
            dataMaster->close();
            delete dataMaster;
            dataMaster=nullptr;
        }
        isPasvMode = false;
        string mesg = "550 Cannot open file for writing\r\n";
        slave.send(mesg.c_str(), (int)mesg.length());
        return;
    }
    string mesg150 = "150 Opening data connection\r\n";
    slave.send(mesg150.c_str(), (int)mesg150.length());
    TcpSocket dataSlave = dataMaster->accept();
    char buf[8192];
    while(true){
        int n =dataSlave.recv(buf, sizeof(buf));
        if(n<=0) break;
        outFile.write(buf,n);
        if(!outFile) throw SocketException("Failed to writing to local disk", false);
    }
    outFile.close();
    dataSlave.close();
    dataMaster->close();
    delete dataMaster;
    dataMaster= nullptr;
    isPasvMode=false;
    string mesg226 = "226 Transfer complete\r\n";
    slave.send(mesg226.c_str(), (int)mesg226.length());
    cout<<"[STOR] Received a file from user: "<<val->username<<endl;
}
catch (SocketException& e){
    cerr << "[ERROR] doStor: " << e.what() << endl;
    if(dataMaster != nullptr){
        dataMaster -> close();
        delete dataMaster;
        dataMaster = nullptr;
    }
    isPasvMode=false;
    string mesg = "426 Connection closed; transfer aborted\r\n";
    slave.send(mesg.c_str(), (int)mesg.length());
}
}

void ftpSession::doRetr(string cmd_argv[], int cmd_argc){
    if(val-> status != STATUS_LOGGEDIN){
        string mesg = "530 Please login first\r\n";
        slave.send(mesg.c_str(), (int)mesg.length());
        return;
    }
    if(!isPasvMode || dataMaster == nullptr){
        string mesg = "425 Use PASV first\r\n";
        slave.send(mesg.c_str(), (int)mesg.length());
        return;
    }
    if(cmd_argc < 2 || cmd_argv[1].empty()){
        string mesg ="501 Missing file name\r\n";
        slave.send(mesg.c_str(), (int)mesg.length());
        if(dataMaster != nullptr){
            dataMaster->close();
            delete dataMaster;
            dataMaster = nullptr;
        }
        isPasvMode = false;
        return;
    }
    string remotePath;
    for( int i =1; i< cmd_argc; i++){
        if(i>1) remotePath += " ";
        remotePath += cmd_argv[i];
    }
    string targetFile;
    if(!ftpDirectoryAccount::resolveSafeFilePath(this->currentUserRoot, remotePath, targetFile)){
        if(dataMaster != nullptr){
            dataMaster -> close();
            delete dataMaster;
            dataMaster = nullptr;
        }
        isPasvMode = false;
        string mesg = "550 File not found or access denied\r\n";
        slave.send(mesg.c_str(), (int)mesg.length());  
        return;
    }
    try{
        ifstream inFile(targetFile, ios::binary);
        if(!inFile.is_open()){
            if(dataMaster != nullptr){
                dataMaster->close();
                delete dataMaster;
                dataMaster = nullptr;
            }
            isPasvMode = false;
            string mesg = "550 Cannot open file for reading\r\n";
            slave.send(mesg.c_str(), (int)mesg.length());
            return;
        }
        string mesg150 = "150 Opening data connection\r\n";
        slave.send(mesg150.c_str(), (int)mesg150.length());
        TcpSocket dataSlave = dataMaster->accept();
        char buf[8192];
        while(inFile){
            inFile.read(buf, sizeof(buf));
            streamsize byteRead = inFile.gcount();
            if(byteRead <= 0) break;
            int totalSent = 0;
            while(totalSent < byteRead){
                int sent = dataSlave.send(buf+ totalSent, (int)(byteRead - totalSent));
                if(sent <= 0) throw SocketException("Failed to send file to client", false);
                totalSent += sent;
            }
        }
        inFile.close();
        dataSlave.close();
        dataMaster->close();
        delete dataMaster;
        dataMaster = nullptr;
        isPasvMode = false;
        string mesg226 = "226 Transfer complete\r\n";
        slave.send(mesg226.c_str(), (int)mesg226.length());
        cout<<"[RETR] Sent a file to user: "<<val->username<<endl;
    }
    catch(SocketException& e){
        cerr <<"[ERROR] doRetr: "<<e.what()<<endl;
        if(dataMaster != nullptr){
            dataMaster->close();
            delete dataMaster;
            dataMaster = nullptr;
        }
        isPasvMode =false;
        string mesg = "426 Connection closed; transfer aborted\r\n";
        slave.send(mesg.c_str(), (int)mesg.length());
}
}

void ftpSession::doQuit(string cmd_argv[], int cmd_argc) {
    string mesg = "221 Goodbye\r\n";
    slave.send(mesg.c_str(), (int)mesg.length());
    this->quitSession = true;
}