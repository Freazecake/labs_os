#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>

struct employee
{
    int    num;
    char   name[10];
    double hours;
};

enum { OP_READ = 1, OP_WRITE = 2, OP_DONE = 3 };
struct request { int op, key; };
struct reply   { int status; employee e; };

bool send_all(SOCKET s, const void* buf, int len)
{
    const char* p = (const char*)buf;
    while (len > 0)
    {
        int n = send(s, p, len, 0);
        if (n <= 0) return false;
        p += n;
        len -= n;
    }
    return true;
}

bool recv_all(SOCKET s, void* buf, int len)
{
    char* p = (char*)buf;
    while (len > 0)
    {
        int n = recv(s, p, len, 0);
        if (n <= 0) return false;
        p += n;
        len -= n;
    }
    return true;
}

bool send_msg(SOCKET s, const void* msg, int len)
{
    std::uint32_t size = (std::uint32_t)len;
    return send_all(s, &size, sizeof(size)) && send_all(s, msg, len);
}

bool recv_msg(SOCKET s, void* msg, int len)
{
    std::uint32_t size = 0;
    if (!recv_all(s, &size, sizeof(size))) return false;
    if (size != (std::uint32_t)len) return false;
    return recv_all(s, msg, len);
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::cout << "usage: client.exe <ip> [port]\n";
        return 1;
    }
    std::string host = argv[1];
    std::string port = argc > 2 ? argv[2] : "12345";

    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
    {
        std::cout << "wsa failed\n";
        return 1;
    }

    addrinfo hints = {};
    hints.ai_family   = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* res = NULL;
    if (getaddrinfo(host.c_str(), port.c_str(), &hints, &res) != 0)
    {
        std::cout << "bad address\n";
        WSACleanup();
        return 1;
    }

    SOCKET s = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (s == INVALID_SOCKET ||
        connect(s, res->ai_addr, (int)res->ai_addrlen) == SOCKET_ERROR)
    {
        std::cout << "connect failed\n";
        freeaddrinfo(res);
        WSACleanup();
        return 1;
    }
    freeaddrinfo(res);

    std::string c;
    while (true)
    {
        std::cout << "(m)odify/(r)ead/(q)uit: ";
        std::cin >> c;
        if (c == "q") break;

        int op = c == "m" ? OP_WRITE : (c == "r" ? OP_READ : 0);
        if (!op) { std::cout << "wrong input!\n"; continue; }

        request rq = { op, 0 };
        std::cout << "key: ";
        std::cin >> rq.key;
        if (!send_msg(s, &rq, sizeof(rq))) break;

        reply rp;
        if (!recv_msg(s, &rp, sizeof(rp))) break;
        if (rp.status != 0) { std::cout << "record not found\n"; continue; }

        std::cout << "num: "   << rp.e.num   << "\n";
        std::cout << "name: "  << rp.e.name  << "\n";
        std::cout << "hours: " << rp.e.hours << "\n";

        if (op == OP_WRITE)
        {
            employee upd = rp.e;
            std::string name;
            std::cout << "new name: ";
            std::cin >> name;
            std::cout << "new hours: ";
            std::cin >> upd.hours;
            std::memset(upd.name, 0, sizeof(upd.name));
            std::strncpy(upd.name, name.c_str(), sizeof(upd.name) - 1);

            std::cout << "press enter to send";
            std::cin.ignore(1000, '\n');
            std::cin.get();
            if (!send_msg(s, &upd, sizeof(upd))) break;
        }

        std::cout << "press enter to end access";
        std::cin.ignore(1000, '\n');
        std::cin.get();

        request done = { OP_DONE, 0 };
        if (!send_msg(s, &done, sizeof(done))) break;
    }

    closesocket(s);
    WSACleanup();
    return 0;
}
