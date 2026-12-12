#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include <windows.h>

#define MAX_MSG 20
struct Header { int head, tail, count, cap; };

int main()
{
    std::string filename;
    int records, size, q;
    while (true)
    {
        std::cout << "enter filename from terminal(1) or env file(2): ";
        if (std::cin >> q && (q == 1 || q == 2))
        {
            break;
        }
        std::cout << "wrong input!";
    }
    if (q == 1)
    {
        std::cout << "enter filename: ";
        std::cin >> filename;
    }
    else
    {
        const char *path = std::getenv("Aleksandrovich");
        if (!path)
        {
            std::cout << "env variable not found!";
            return 1;
        }
        std::ifstream fi(path);
        fi >> filename;
    }
    std::cout << "enter number of records: ";
    std::cin >> records;
    std::cout << "enter number of sender processes: ";
    std::cin >> size;

    long long total = sizeof(Header) + (long long)records * MAX_MSG;
    {
        std::ofstream fin(filename, std::ios::binary);
        fin.seekp(total - 1);
        fin.put(0);
    }
    HANDLE hFile = CreateFileA(filename.c_str(), GENERIC_READ | GENERIC_WRITE,
                               FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                               OPEN_EXISTING, 0, NULL);
    HANDLE hMap  = CreateFileMappingA(hFile, NULL, PAGE_READWRITE, 0,
                                      (DWORD)total, "MsgQ_map");
    char* base   = (char*)MapViewOfFile(hMap, FILE_MAP_ALL_ACCESS, 0, 0, 0);
    memset(base, 0, (size_t)total);
    Header* h = (Header*)base;
    h->cap = records;

    HANDLE mx    = CreateMutexA(NULL, FALSE, "MsgQ_mx");
    HANDLE items = CreateSemaphoreA(NULL, 0, records, "MsgQ_items");
    HANDLE slots = CreateSemaphoreA(NULL, records, records, "MsgQ_slots");
    HANDLE ready = CreateSemaphoreA(NULL, 0, size, "MsgQ_ready");
    HANDLE stop  = CreateEventA(NULL, TRUE, FALSE, "MsgQ_stop");

    std::string command = "sender.exe " + filename;
    for (int i = 0; i < size; ++i)
    {
        STARTUPINFOA si = { sizeof(si) };
        PROCESS_INFORMATION pi;
        CreateProcessA(NULL, command.data(), NULL, NULL, TRUE, 0, NULL, NULL,
                       &si[i], &pi[i]);
        
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }
    
    for (int i = 0; i < size; ++i) WaitForSingleObject(ready, INFINITE);

    std::string c;
    while (true) {
        std::cout << "(r)ead/(q)uit: "; std::cin >> c;
        if (c == "q") break;
        if (c != "r") continue;

        WaitForSingleObject(items, INFINITE);

                WaitForSingleObject(mx, INFINITE);
        char* rec = base + sizeof(Header) + (size_t)h->head * MAX_MSG;
        std::cout << "msg: [" << rec << "]\n";
        h->head = (h->head + 1) % records;
        h->count--;
        ReleaseMutex(mx);
        ReleaseSemaphore(slots, 1, NULL);
    }

    SetEvent(stop);
    UnmapViewOfFile(base);
    CloseHandle(hMap);   CloseHandle(hFile);
    CloseHandle(mx);     CloseHandle(items);
    CloseHandle(slots);  CloseHandle(ready);
    CloseHandle(stop);
    return 0;
}
