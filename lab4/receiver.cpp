#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include <windows.h>

#define MAX_MSG 20
#define ENV_VAR "Aleksandrovich"

struct Header { int head, tail, count, cap; };

int main()
{
    int q;
    while (true)
    {
        std::cout << "enter filename from terminal(1) or env(2): ";
        if (std::cin >> q && (q == 1 || q == 2))
            break;
        if (std::cin.eof())
            return 1;
        std::cin.clear();
        std::cin.ignore(10000, '\n');
        std::cout << "wrong input!\n";
    }

    std::string filename;
    if (q == 1)
    {
        std::cout << "enter filename: ";
        std::cin.ignore(10000, '\n');
        std::getline(std::cin, filename);
    }
    else
    {
        char* value = nullptr;
        size_t len = 0;
        if (_dupenv_s(&value, &len, ENV_VAR) != 0 || !value || !*value)
        {
            std::cout << "env variable not found!\n";
            return 1;
        }
        filename = value;
        free(value);
    }

    int records = 0, size = 0;
    std::cout << "enter number of records: ";
    std::cin >> records;
    std::cout << "enter number of sender processes: ";
    std::cin >> size;
    if (records <= 0 || size <= 0)
    {
        std::cout << "wrong input!\n";
        return 1;
    }

    long long total = sizeof(Header) + (long long)records * MAX_MSG;
    std::ofstream fin(filename, std::ios::binary);
    fin.seekp(total - 1);
    fin.put(0);
    fin.close();

    HANDLE hFile = CreateFileA(filename.c_str(), GENERIC_READ | GENERIC_WRITE,
                               FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                               OPEN_EXISTING, 0, NULL);
    if (hFile == INVALID_HANDLE_VALUE)
    {
        std::cout << "cannot open file\n";
        return 1;
    }

    SetLastError(0);
    HANDLE hMap = CreateFileMappingA(hFile, NULL, PAGE_READWRITE, 0,
                                     (DWORD)total, "MsgQ_map");
    if (!hMap || GetLastError() == ERROR_ALREADY_EXISTS)
    {
        std::cout << "cannot create queue\n";
        return 1;
    }
    char* base = (char*)MapViewOfFile(hMap, FILE_MAP_ALL_ACCESS, 0, 0, 0);
    if (!base)
    {
        std::cout << "cannot map file\n";
        return 1;
    }
    memset(base, 0, (size_t)total);
    Header* h = (Header*)base;
    h->cap = records;

    HANDLE mx    = CreateMutexA(NULL, FALSE, "MsgQ_mx");
    HANDLE items = CreateSemaphoreA(NULL, 0, records, "MsgQ_items");
    HANDLE slots = CreateSemaphoreA(NULL, records, records, "MsgQ_slots");
    HANDLE ready = CreateSemaphoreA(NULL, 0, size, "MsgQ_ready");
    HANDLE stop  = CreateEventA(NULL, TRUE, FALSE, "MsgQ_stop");
    if (!mx || !items || !slots || !ready || !stop)
    {
        std::cout << "cannot create sync objects\n";
        return 1;
    }

    std::vector<PROCESS_INFORMATION> procs;
    std::string command = "sender.exe \"" + filename + "\"";
    bool ok = true;
    for (int i = 0; i < size && ok; ++i)
    {
        std::string cmd = command;
        STARTUPINFOA si = {};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi;
        if (!CreateProcessA(NULL, &cmd[0], NULL, NULL, FALSE,
                            CREATE_NEW_CONSOLE, NULL, NULL, &si, &pi))
        {
            std::cout << "cannot start sender.exe\n";
            ok = false;
            break;
        }
        procs.push_back(pi);
    }

    for (size_t i = 0; ok && i < procs.size(); ++i)
    {
        if (WaitForSingleObject(ready, 10000) != WAIT_OBJECT_0)
        {
            std::cout << "sender is not ready\n";
            ok = false;
        }
    }

    std::string c;
    while (ok)
    {
        std::cout << "(r)ead/(q)uit: ";
        if (!(std::cin >> c))
            break;
        if (c == "q")
            break;
        if (c != "r")
            continue;

        if (WaitForSingleObject(items, 0) != WAIT_OBJECT_0)
        {
            std::cout << "waiting for a message...\n" << std::flush;
            WaitForSingleObject(items, INFINITE);
        }
        WaitForSingleObject(mx, INFINITE);
        char* rec = base + sizeof(Header) + (size_t)h->head * MAX_MSG;
        std::cout << "msg: [" << rec << "]\n";
        h->head = (h->head + 1) % h->cap;
        h->count--;
        ReleaseMutex(mx);
        ReleaseSemaphore(slots, 1, NULL);
    }

    SetEvent(stop);
    for (auto& p : procs)
    {
        WaitForSingleObject(p.hProcess, 1000);
        TerminateProcess(p.hProcess, 0);
        CloseHandle(p.hThread);
        CloseHandle(p.hProcess);
    }

    CloseHandle(mx);
    CloseHandle(items);
    CloseHandle(slots);
    CloseHandle(ready);
    CloseHandle(stop);
    UnmapViewOfFile(base);
    CloseHandle(hMap);
    CloseHandle(hFile);
    return ok ? 0 : 1;
}
