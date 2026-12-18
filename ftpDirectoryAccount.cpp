#include "ftpDirectoryAccount.h"
#include <filesystem>
#include <iostream>

namespace fs = std::filesystem;

string ftpDirectoryAccount::initUserDirectory(const string& username){
    string userRoot = "./FTP_ROOT/" + username;
    try{
        if(!fs::exists(userRoot)){
            fs::create_directories(userRoot + "/Documents");
            fs::create_directories(userRoot + "/Images");
            fs::create_directories(userRoot + "/Uploads");
            cout<<"Created user root:"<<userRoot<<endl;
        }
    } catch(const exception& e){
        cerr<<"Error initUserDirectionary:"<<e.what()<<endl;
    }
    return userRoot;
}

string ftpDirectoryAccount::getDirectoryList(const string& userRoot){
    string result = "";
    try{
        if(fs::exists(userRoot) && fs::is_directory(userRoot)){
            for(const auto& entry : fs::directory_iterator(userRoot)){
                if(entry.is_directory()){
                    result += entry.path().filename().string() + "/\r\n";
                }
            }
        }
    } catch(const exception& e){
        cerr<< "Error getDirectoryList:"<< e.what() << endl;
    }
    return result;
}

bool ftpDirectoryAccount::isSafePath(const string& subPath){
    return subPath.find("..") == string::npos;
}

bool ftpDirectoryAccount::resolveSafeFilePath(const string& userRoot, const string& relativePath, string& outFullPath) {
    outFullPath = "";
    if (userRoot.empty() || relativePath.empty()) {
        return false;
    }

    // 1. Chặn các ký tự nguy hiểm (".." hoặc ổ đĩa "C:...")
    if (!isSafePath(relativePath) || relativePath.find(':') != string::npos) {
        return false;
    }

    // 2. Bỏ dấu '/' hoặc '\' ở đầu nếu Client gửi dạng "/Documents/a.txt"
    string cleanPath = relativePath;
    while (!cleanPath.empty() && (cleanPath.front() == '/' || cleanPath.front() == '\\')) {
        cleanPath.erase(cleanPath.begin());
    }
    if (cleanPath.empty()) {
        return false;
    }

    try {
        fs::path rootAbs = fs::weakly_canonical(fs::path(userRoot));
        fs::path targetAbs = fs::weakly_canonical(rootAbs / fs::path(cleanPath));

        // 3. Đảm bảo đường dẫn đích nằm hoàn toàn bên trong thư mục của user
        fs::path rel = targetAbs.lexically_relative(rootAbs);
        string relStr = rel.string();
        if (rel.empty() || relStr == "." || relStr.rfind("..", 0) == 0) {
            return false;
        }

        // 4. Kiểm tra file có tồn tại và phải là file thường (không phải thư mục)
        if (!fs::exists(targetAbs) || !fs::is_regular_file(targetAbs)) {
            return false;
        }

        outFullPath = targetAbs.string();
        return true;
    } catch (const exception& e) {
        cerr << "Error resolveSafeFilePath: " << e.what() << endl;
        return false;
    }
}