// SPDX-License-Identifier: MIT

// A stand-in for a program that refuses its command line, for the tests of cmake/check_bad_command_line.cmake: prints
// its second argument to stderr and exits with its first.

#include <cstdio>
#include <cstdlib>

int main(int argc, char** argv)
{
    if (argc < 3)
    {
        return 3;
    }

    std::fprintf(stderr, "%s\n", argv[2]);

    return std::atoi(argv[1]);
}
