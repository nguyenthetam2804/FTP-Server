#ifndef _FTP_TCP_SERVER_H_
#define _FTP_TCP_SERVER_H_
#include "severSocket/tcpserver.h"
class FtpServer : public TCPServer{
    public:
    FtpServer(unsigned short port = 21);
    ~FtpServer();
    protected:
    void startNewSession(TcpSocket slave) override;
    void initCmd() override;
    private:
    int readCmd(TcpSocket& slave, string& cmdLine);
    unsigned short parseCmd(const string& cmdLine, string cmd_argv[], int& cmd_argc);
};
#endif