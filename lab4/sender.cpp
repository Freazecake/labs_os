#include <cstring>
#include <iostream>
#include <string>
#include <windows.h>

#define MAX_MSG 20

struct Header { int head, tail, count, cap; };

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::cout << "usage: sender.exe <file>\n";
        return 1;
    }
    std::string filename = argv[1];

    HANDLE hFile = CreateFileA(filename.c_str(), GENERIC_READ | GENERIC_WRITE,
                               FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                               OPEN_EXISTING, 0, NULL);
    if (hFile == INVALID_HANDLE_VALUE)
    {
        std::cout << "no file\n";
        return 1;
    }

    HANDLE hMap = OpenFileMappingA(FILE_MAP_ALL_ACCESS, FALSE, "MsgQ_map");
    if (!hMap)
    {
        std::cout << "no queue\n";
        CloseHandle(hFile);
        return 1;
    }
    char* base = (char*)MapViewOfFile(hMap, FILE_MAP_ALL_ACCESS, 0, 0, 0);
    if (!base)
    {
        std::cout << "cannot map queue\n";
        CloseHandle(hMap);
        CloseHandle(hFile);
        return 1;
    }
    Header* h = (Header*)base;

    HANDLE mx    = OpenMutexA(SYNCHRONIZE | MUTEX_MODIFY_STATE, FALSE, "MsgQ_mx");
    HANDLE items = OpenSemaphoreA(SYNCHRONIZE | SEMAPHORE_MODIFY_STATE, FALSE, "MsgQ_items");
    HANDLE slots = OpenSemaphoreA(SYNCHRONIZE | SEMAPHORE_MODIFY_STATE, FALSE, "MsgQ_slots");
    HANDLE ready = OpenSemaphoreA(SYNCHRONIZE | SEMAPHORE_MODIFY_STATE, FALSE, "MsgQ_ready");
    HANDLE stop  = OpenEventA(SYNCHRONIZE, FALSE, "MsgQ_stop");
    if (!mx || !items || !slots || !ready || !stop)
    {
        std::cout << "cannot open queue objects\n";
        return 1;
    }

    ReleaseSemaphore(ready, 1, NULL);

    std::string c;
    while (true)
    {
        if (WaitForSingleObject(stop, 0) == WAIT_OBJECT_0)
        {
            std::cout << "receiver stopped\n";
            break;
        }

        std::cout << "(s)end/(q)uit: ";
        if (!(std::cin >> c))
            break;
        if (c == "q")
            break;
        if (c != "s")
            continue;

        std::cin.ignore(10000, '\n');
        std::string msg;
        std::cout << "msg: ";
        std::getline(std::cin, msg);
        if (!std::cin)
            break;
        if (msg.size() >= MAX_MSG)
        {
            std::cout << "too long!\n";
            continue;
        }

        HANDLE w[2] = { slots, stop };
        DWORD r = WaitForMultipleObjects(2, w, FALSE, 0);
        if (r == WAIT_TIMEOUT)
        {
            std::cout << "queue is full, waiting for receiver...\n" << std::flush;
            r = WaitForMultipleObjects(2, w, FALSE, INFINITE);
        }
        if (r != WAIT_OBJECT_0)
        {
            std::cout << "receiver stopped\n";
            break;
        }

        WaitForSingleObject(mx, INFINITE);
        char* rec = base + sizeof(Header) + h->tail * MAX_MSG;
        memset(rec, 0, MAX_MSG);
        memcpy(rec, msg.c_str(), msg.size());
        h->tail = (h->tail + 1) % h->cap;
        h->count++;
        ReleaseMutex(mx);
        ReleaseSemaphore(items, 1, NULL);

        std::cout << "sent\n";
    }

    CloseHandle(mx);
    CloseHandle(items);
    CloseHandle(slots);
    CloseHandle(ready);
    CloseHandle(stop);
    UnmapViewOfFile(base);
    CloseHandle(hMap);
    CloseHandle(hFile);
    return 0;
}
