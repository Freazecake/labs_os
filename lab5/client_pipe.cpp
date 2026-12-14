#include <windows.h>
#include <cstring>
#include <iostream>
#include <string>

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

int main(int argc, char** argv)
{
    std::string pipename = argc > 1 ? argv[1] : PIPE_NAME;

    HANDLE h = CreateFileA(pipename.c_str(), GENERIC_READ | GENERIC_WRITE, 0, NULL,
                           OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE)
    {
        std::cout << "connect failed\n";
        return 1;
    }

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
        if (!write_msg(h, &rq, sizeof(rq))) break;

        reply rp;
        if (!read_msg(h, &rp, sizeof(rp))) break;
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
            if (!write_msg(h, &upd, sizeof(upd))) break;
        }

        std::cout << "press enter to end access";
        std::cin.ignore(1000, '\n');
        std::cin.get();

        request done = { OP_DONE, 0 };
        if (!write_msg(h, &done, sizeof(done))) break;
    }

    CloseHandle(h);
    return 0;
}
