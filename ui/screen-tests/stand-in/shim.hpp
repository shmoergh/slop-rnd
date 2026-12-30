#pragma once
#include <string>
#include <fstream>
#include <map>
#include <cstdio>
#include <cstdlib>
#include <cstdarg>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <poll.h>
#include <termios.h>
#include "linux/fb.h"
#include "linux/input.h"
#include <atomic>
#include <mutex>
#include <thread>
#include <condition_variable>
#include <filesystem>
#include <sstream>
#include <iostream>
inline std::string R(std::string p) {
    static std::string root = getenv("SLOP_ROOT");
    for (const char* s : {"/dev/fb0", "/dev/input", "/dev/snd", "/sys/", "/tmp/superdirt", "/tmp/slop2", "/proc/"}) if (p.rfind(s, 0) == 0) return root + p;
    size_t at = p.find("/usr/share/consolefonts/"); if (at != std::string::npos) return p.substr(0, at) + root + "/fonts/" + p.substr(at + 24);
    return p;
}
inline int shim_open(const std::string& p, int f, int m = 0644) { return open(R(p).c_str(), f, m); }
inline int shim_access(const char* p, int m) { return access(R(p).c_str(), m); }
inline DIR* shim_opendir(const char* p) { return opendir(R(p).c_str()); }
inline FILE* shim_popen(const std::string& c, const char* m) { std::string r = R(c); if (r.rfind("zcat ", 0) == 0) r = "cat " + r.substr(5); return popen(r.c_str(), m); }
inline int shim_ioctl(int fd, unsigned long q, void* p = nullptr) {
    if (q == FBIOGET_VSCREENINFO) { *(fb_var_screeninfo*)p = {800, 1280, 32}; return 0; }
    if (q == FBIOGET_FSCREENINFO) { *(fb_fix_screeninfo*)p = {3200}; return 0; }
    if (q == EVIOCGABS(0) || q == EVIOCGABS(1)) { *(input_absinfo*)p = {0, 0, q == EVIOCGABS(0) ? 799 : 1279, 0, 0, 0}; return 0; }
    if (q == 0x7001) { memset(p, 0, 96); char path[1024]; fcntl(fd, F_GETPATH, path); if (strstr(path, "event1")) memset(p, 0xff, 96); return 96; }
    if (q == 0x6002) { *(input_id*)p = getenv("JEDEL") ? input_id{3, 0x5566, 8, 1} : input_id{3, 0x046d, 0xc31c, 1}; return 0; }
    if (q == 0x6001) { memset(p, 0, 96); return 96; }
    return 0;
}
inline int shim_ioctl(int, unsigned long, int) { return 0; }
inline int shim_fadvise(...) { return 0; }
namespace std { struct shimstream : ifstream { shimstream(const string& p) : basic_ifstream<char>(R(p)) {} shimstream(const string& p, ios_base::openmode m) : basic_ifstream<char>(R(p), m) {} }; struct shimout : ofstream { shimout(const string& p) : basic_ofstream<char>(R(p)) {} }; }
#define open(...) shim_open(__VA_ARGS__)
#define access(...) shim_access(__VA_ARGS__)
#define opendir(...) shim_opendir(__VA_ARGS__)
#define popen(...) shim_popen(__VA_ARGS__)
#define ioctl(...) shim_ioctl(__VA_ARGS__)
#define posix_fadvise(...) shim_fadvise(__VA_ARGS__)
#define POSIX_FADV_WILLNEED 0
#define ifstream shimstream
#define ofstream shimout
#define SOCK_NONBLOCK 0x10000
inline int shim_socket(int d, int t, int p) { int s = socket(d, t & 0xffff, p); if (t & 0x10000) fcntl(s, F_SETFL, O_NONBLOCK); return s; }
#define socket(...) shim_socket(__VA_ARGS__)

#include <arpa/inet.h>
#include <cstdlib>
inline uint16_t shim_port(uint16_t p) { const char* e = getenv("SLOP_PORTS"); if (e && (p == 57110 || p == 57120)) p = uint16_t(p + atoi(e)); return uint16_t(p << 8 | p >> 8); }
#undef htons
#define htons(x) shim_port(uint16_t(x))
