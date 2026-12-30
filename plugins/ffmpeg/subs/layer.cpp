// The console's side of subs.c: memory, pictures for the GPU, the font files beside Jupiter, and drawing. See subs.h
// No memory is taken when less than "floor" MB would stay free: the film's own needs come first, subtitles then go on with half the resolution or as plain lines
#include "jupiter_plugin.h"
#include "jupiter_d3d.h"
#include <xgraphics.h>
#include "subs.h"
#include "layer.h"
extern "C" int jx_free_mb(void);
static bool fits(unsigned bytes, int floor) { return jx_free_mb() - (int)((bytes + 1048575) >> 20) >= floor; }
extern "C" void* jx_subs_page(unsigned bytes, int floor) { return fits(bytes, floor) ? VirtualAlloc(NULL, bytes, MEM_RESERVE | MEM_COMMIT | MEM_LARGE_PAGES, PAGE_READWRITE) : NULL; } extern "C" void jx_subs_unpage(void* p) { if (p) VirtualFree(p, 0, MEM_RELEASE); }
extern "C" void* jx_subs_picture(unsigned bytes, int floor) { return fits(bytes, floor) ? XPhysicalAlloc(bytes, MAXULONG_PTR, 4096, PAGE_READWRITE) : NULL; } extern "C" void jx_subs_unpicture(void* p) { if (p) XPhysicalFree(p); }      // cached: it is read while it is mixed. subs.c writes the cache back
extern "C" void* jx_subs_keep(unsigned bytes) { return malloc(bytes); } extern "C" void jx_subs_unkeep(void* p) { free(p); }      // not FFmpeg's malloc: that one gives the film up when there is no memory
extern "C" void* jx_subs_font(const char* name, unsigned* bytes)
{
    char p[128]; _snprintf_s(p, _TRUNCATE, "game:\\media\\fonts\\%s", name); HANDLE f = CreateFile(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL); if (f == INVALID_HANDLE_VALUE) return NULL; *bytes = GetFileSize(f, NULL); if (*bytes != INVALID_FILE_SIZE && *bytes >= 12) return f; CloseHandle(f); return NULL;
}
extern "C" int jx_subs_read(void* f, unsigned at, void* to, int n) { DWORD k = 0; return SetFilePointer(f, at, NULL, FILE_BEGIN) == at && ReadFile(f, to, n, &k, NULL) ? (int)k : -1; } extern "C" void jx_subs_shut(void* f) { CloseHandle(f); }
extern "C" void jx_subs_log(const char* text) { jupiter::log("%s", text); }
// ---- display thread: over the picture, one pixel of the image on one of the screen (while the picture moves they are stretched). The shaders are set, the texture's place is 0
void subsDraw(D3DDevice* dev, const SubsImage& q, float x, float y, float w, float h, void (*quad)(float, float, float, float, float, float))
{
    static D3DTexture tex[4][4]; static int turn, id; static bool any; if (!q.n) return;
    if (!any || q.id != id) { any = true; id = q.id; turn = (turn + 1) & 3; ZeroMemory(tex[turn], sizeof tex[turn]); for (int i = 0; i < q.n; i++) { const SubsPiece& p = q.p[i]; XGSetTextureHeaderEx(p.w, p.h, 1, 0, D3DFMT_LIN_A8R8G8B8, 0, 0, 0, 0, p.step, &tex[turn][i], NULL, NULL); XGOffsetResourceAddress(&tex[turn][i], (void*)p.px); dev->InvalidateGpuCache((void*)p.px, (p.step * p.h + 4095) & ~4095, 0); } }
    const float kx = w / q.w, ky = h / q.h, x0 = floorf(x + .5f), y0 = floorf(y + .5f); dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE); dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE); dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    for (int i = 0; i < q.n; i++) { const SubsPiece& p = q.p[i]; dev->SetTexture(0, &tex[turn][i]); quad(x0 + p.x * kx, y0 + p.y * ky, p.w * kx, p.h * ky, 1, 1); } dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE); dev->SetTexture(0, NULL);
}
