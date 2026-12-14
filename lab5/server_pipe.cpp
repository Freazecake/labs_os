#define _WIN32_WINNT 0x0600
#include <windows.h>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#define PIPE_NAME "\\\\.\\pipe\\lab5"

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

bool write_msg(HANDLE h, const void* msg, int len)
{
    DWORD written = 0;
    return WriteFile(h, msg, len, &written, NULL) && written == (DWORD)len;
}

bool read_msg(HANDLE h, void* msg, int len)
{
    DWORD got = 0;
    if (!ReadFile(h, msg, len, &got, NULL)) return false;
    return got == (DWORD)len;
}

DWORD WINAPI serve_client(LPVOID p)
{
    HANDLE h = (HANDLE)p;
    if (!ConnectNamedPipe(h, NULL) && GetLastError() != ERROR_PIPE_CONNECTED)
        return 0;

    request rq;
    while (read_msg(h, &rq, sizeof(rq)))
    {
        if (rq.op == OP_READ)
        {
            int idx = find_record(rq.key);
            reply rp = {};
            rp.status = 1;
            if (idx < 0) { write_msg(h, &rp, sizeof(rp)); continue; }

            lock_read(&locks[idx]);
            rp.status = 0;
            rp.e      = records[idx];
            bool ok   = write_msg(h, &rp, sizeof(rp));

            request done;
            if (ok)
                while (read_msg(h, &done, sizeof(done)) && done.op != OP_DONE) {}
            unlock_read(&locks[idx]);
        }
        else if (rq.op == OP_WRITE)
        {
            int idx = find_record(rq.key);
            reply rp = {};
            rp.status = 1;
            if (idx < 0) { write_msg(h, &rp, sizeof(rp)); continue; }

            lock_write(&locks[idx]);
            rp.status = 0;
            rp.e      = records[idx];
            bool ok   = write_msg(h, &rp, sizeof(rp));

            if (ok)
            {
                employee upd;
                if (read_msg(h, &upd, sizeof(upd)))
                {
                    upd.num      = records[idx].num;
                    records[idx] = upd;
                }
                request done;
                while (read_msg(h, &done, sizeof(done)) && done.op != OP_DONE) {}
            }
            unlock_write(&locks[idx]);
        }
        else break;
    }

    return 0;
}

int main()
{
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

    int clients;
    std::cout << "enter number of clients: ";
    std::cin >> clients;

    std::vector<HANDLE> pipes;
    for (int i = 0; i < clients; ++i)
    {
        HANDLE h = CreateNamedPipeA(PIPE_NAME, PIPE_ACCESS_DUPLEX,
                                    PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT,
                                    PIPE_UNLIMITED_INSTANCES,
                                    sizeof(reply), sizeof(request), 0, NULL);
        if (h == INVALID_HANDLE_VALUE)
        {
            std::cout << "pipe failed\n";
            return 1;
        }
        pipes.push_back(h);
    }

    std::vector<HANDLE> threads;
    for (int i = 0; i < (int)pipes.size(); ++i)
        threads.push_back(CreateThread(NULL, 0, serve_client, (LPVOID)pipes[i], 0, NULL));

    std::string command = "client_pipe.exe " PIPE_NAME;
    for (int i = 0; i < clients; ++i)
    {
        std::vector<char> line(command.begin(), command.end());
        line.push_back(0);
        STARTUPINFOA si = { sizeof(si) };
        PROCESS_INFORMATION pi;
        if (CreateProcessA(NULL, line.data(), NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi))
        {
            CloseHandle(pi.hProcess);
            CloseHandle(pi.hThread);
        }
    }

    for (int i = 0; i < (int)threads.size(); ++i)
    {
        WaitForSingleObject(threads[i], INFINITE);
        CloseHandle(threads[i]);
    }
    for (int i = 0; i < (int)pipes.size(); ++i)
    {
        DisconnectNamedPipe(pipes[i]);
        CloseHandle(pipes[i]);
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

    return 0;
}
