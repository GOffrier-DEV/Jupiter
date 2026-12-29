// The buffered reader of src/games_files.h against plain reads: thousands of random positions and sizes must give the same bytes, and the same refusals at the end of the file.
#include <windows.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
static const char* disk(const char* p, char*, size_t) { return p; }
#include "../build/file_part.h"
int main()
{
    const char* path = "..\\build\\file_test.bin"; const DWORD N = 700001; BYTE* all = new BYTE[N]; srand(5); for (DWORD i = 0; i < N; i++) all[i] = (BYTE)(rand() >> 3); FILE* w = fopen(path, "wb"); fwrite(all, 1, N, w); fclose(w); BYTE* b = new BYTE[400000]; int bad = 0, n = 0;
    { File f(path); if (!f.read(0, b, 0x971A) || memcmp(b, all, 0x971A)) { printf("a package header is not read\n"); bad++; } }
    for (int file = 0; file < 60; file++) { File f(path); DWORD at = 0; for (int i = 0; i < 400; i++, n++) { const int k = rand() % 6; const DWORD size = k < 3 ? rand() % 64 + 1 : k < 5 ? rand() % 40000 + 1 : (rand() * 13) % 300000 + 1; if (rand() % 3) at = (DWORD)(((unsigned)rand() << 15 | rand()) % (N + 3000)); const bool should = at <= N && size <= N - at, did = f.read(at, b, size); if (should != did || (did && memcmp(b, all + at, size))) { if (bad++ < 5) printf("wrong at %u size %u: %d instead of %d\n", at, size, did, should); } at += size; } }
    DeleteFileA(path); printf(bad ? "FAIL, %d of %d\n" : "PASS, %d wrong of %d reads\n", bad, n); return bad != 0;
}
