## Test environments

- Local: Windows 11, R 4.5.2
- GitHub Actions: macOS, Windows, Ubuntu (R devel, release, oldrel-1, oldrel-2)
- R-hub: Linux, Windows, macOS (x86_64, arm64), sanitizers (ASan, UBSan, M1-SAN), valgrind, rchk, clang 22 and 23 with libc++, gcc 16, LTO

## R CMD check results

0 errors | 0 warnings | 0 notes

- The installed size can exceed 5 MB on some platforms (compiled C++ code).

## Reverse dependencies

httpgd: CRAN's 2.1.4 was checked against this version, no problems.
