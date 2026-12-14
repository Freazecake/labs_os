#define _WIN32_WINNT 0x0600
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

struct employee
{
    int    num;
    char   name[10];
    double hours;
};

enum { OP_READ = 1, OP_WRITE = 2, OP_DONE = 3 };
struct request { int op, key; };
struct reply   { int status; employee e; };

struct rwlock
{
    CRITICAL_SECTION   cs;
    CONDITION_VARIABLE cv;
    int  readers;
    bool writer;
};

std::vector<employee> records;
std::vector<rwlock>   locks;

void lock_init(rwlock* l)
{
    InitializeCriticalSection(&l->cs);
    InitializeConditionVariable(&l->cv);
    l->readers = 0;
    l->writer  = false;
}

void lock_read(rwlock* l)
{
    EnterCriticalSection(&l->cs);
    while (l->writer) SleepConditionVariableCS(&l->cv, &l->cs, INFINITE);
    l->readers++;
    LeaveCriticalSection(&l->cs);
}

void unlock_read(rwlock* l)
{
    EnterCriticalSection(&l->cs);
    if (--l->readers == 0) WakeAllConditionVariable(&l->cv);
    LeaveCriticalSection(&l->cs);
}

void lock_write(rwlock* l)
{
    EnterCriticalSection(&l->cs);
    while (l->writer || l->readers > 0) SleepConditionVariableCS(&l->cv, &l->cs, INFINITE);
    l->writer = true;
    LeaveCriticalSection(&l->cs);
}

void unlock_write(rwlock* l)
{
    EnterCriticalSection(&l->cs);
    l->writer = false;
    WakeAllConditionVariable(&l->cv);
    LeaveCriticalSection(&l->cs);
}

int find_record(int key)
{
    for (int i = 0; i < (int)records.size(); ++i)
        if (records[i].num == key) return i;
    return -1;
}

void print_records()
{
    std::cout << "num name hours\n";
    for (int i = 0; i < (int)records.size(); ++i)
        std::cout << records[i].num << " " << records[i].name
                  << " " << records[i].hours << "\n";
}

void save_file(const std::string& filename)
{
    std::ofstream fout(filename, std::ios::binary | std::ios::trunc);
    for (int i = 0; i < (int)records.size(); ++i)
        fout.write((const char*)&records[i], sizeof(employee));
}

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

DWORD WINAPI serve_client(LPVOID p)
{
    SOCKET s = (SOCKET)(std::uintptr_t)p;
    request rq;

    while (recv_msg(s, &rq, sizeof(rq)))
    {
        if (rq.op == OP_READ)
        {
            int idx = find_record(rq.key);
            reply rp = {};
            rp.status = 1;
            if (idx < 0) { send_msg(s, &rp, sizeof(rp)); continue; }

            lock_read(&locks[idx]);
            rp.status = 0;
            rp.e      = records[idx];
            bool ok   = send_msg(s, &rp, sizeof(rp));

            request done;
            if (ok)
                while (recv_msg(s, &done, sizeof(done)) && done.op != OP_DONE) {}
            unlock_read(&locks[idx]);
        }
        else if (rq.op == OP_WRITE)
        {
            int idx = find_record(rq.key);
            reply rp = {};
            rp.status = 1;
            if (idx < 0) { send_msg(s, &rp, sizeof(rp)); continue; }

            lock_write(&locks[idx]);
            rp.status = 0;
            rp.e      = records[idx];
            bool ok   = send_msg(s, &rp, sizeof(rp));

            if (ok)
            {
                employee upd;
                if (recv_msg(s, &upd, sizeof(upd)))
                {
                    upd.num    = records[idx].num;
                    records[idx] = upd;
                }
                request done;
                while (recv_msg(s, &done, sizeof(done)) && done.op != OP_DONE) {}
            }
            unlock_write(&locks[idx]);
        }
        else break;
    }

    closesocket(s);
    return 0;
}

int main()
{
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
    {
        std::cout << "wsa failed\n";
        return 1;
    }

    std::string filename;
    int count;
    std::cout << "enter filename: ";
    std::cin >> filename;
    std::cout << "enter number of records: ";
    std::cin >> count;

    for (int i = 0; i < count; ++i)
    {
        employee e;
        std::memset(&e, 0, sizeof(e));
        std::string name;
        std::cout << "enter num name hours: ";
        std::cin >> e.num >> name >> e.hours;
        std::strncpy(e.name, name.c_str(), sizeof(e.name) - 1);
        records.push_back(e);
    }

    save_file(filename);
    std::cout << "created file:\n";
    print_records();

    locks.resize(records.size());
    for (int i = 0; i < (int)locks.size(); ++i) lock_init(&locks[i]);

    int port, clients;
    std::cout << "enter port (0 for 12345): ";
    std::cin >> port;
    if (port <= 0) port = 12345;
    std::cout << "enter number of clients: ";
    std::cin >> clients;

    SOCKET ls = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (ls == INVALID_SOCKET) { std::cout << "socket failed\n"; return 1; }

    sockaddr_in addr = {};
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port        = htons((u_short)port);
    if (bind(ls, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR)
    {
        std::cout << "bind failed\n";
        return 1;
    }
    listen(ls, SOMAXCONN);
    std::cout << "listening on port " << port << "\n";

    std::vector<HANDLE> threads;
    for (int i = 0; i < clients; ++i)
    {
        std::cout << "waiting for client...\n";
        SOCKET s = accept(ls, NULL, NULL);
        if (s == INVALID_SOCKET) break;
        threads.push_back(CreateThread(NULL, 0, serve_client,
                                       (LPVOID)(std::uintptr_t)s, 0, NULL));
    }
    closesocket(ls);

    for (int i = 0; i < (int)threads.size(); ++i)
    {
        WaitForSingleObject(threads[i], INFINITE);
        CloseHandle(threads[i]);
    }

    save_file(filename);
    std::cout << "modified file:\n";
    print_records();

    std::string c;
    while (true)
    {
        std::cout << "(q)uit: ";
        std::cin >> c;
        if (c == "q") break;
    }

    WSACleanup();
    return 0;
}
