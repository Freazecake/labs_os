#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include <windows.h>

int main()
{
    std::string filename;
    std::cout << "enter filename: ";
    std::cin >> filename;

    std::ofstream fin(filename, std::ios::binary);

    int size, q;
    while (true)
    {
        std::cout << "enter size from terminal(1) or env file(2): ";
        if (std::cin >> q && (q == 1 || q == 2))
        {
            break;
        }
        std::cout << "wrong input!";
    }
    if (q == 1)
    {
        std::cout << "enter number of sender processes: ";
        std::cin >> size;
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
        fi >> size;
    }

    std::string command = "sender.exe " + filename;
    std::vector<HANDLE> senders(size);
    std::vector<STARTUPINFOA> si(size);
    std::vector<PROCESS_INFORMATION> pi(size);
    for (int i = 0; i < size; ++i)
    {
        CreateProcessA(NULL, command.data(), NULL, NULL, TRUE, 0, NULL, NULL,
                       &si[i], &pi[i]);
    }
    
    WaitForMultipleObjects(senders.data(), TRUE, INFINITE);
}
