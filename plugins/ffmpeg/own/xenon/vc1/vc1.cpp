// VC-1 and WMV3 on the GPU: the one file for the SDK's compiler. Folder compat first in the include path (stdint.h)
#include "vc1gpu.cpp"
extern "C" unsigned jx_vc1_room() { MEMORYSTATUS m; GlobalMemoryStatus(&m); return (unsigned)(m.dwAvailPhys >> 20); }      // MB
extern "C" { int jx_vc1_shaders; }                                           // 0 not made, 1 made, -1 this device could not. The shaders go with the device, and so does this: the next film makes them again
extern "C" void jx_vc1_stop() { vc1gpu_exit(); jx_vc1_shaders = 0; }                             // the thread that owns the device, no film open
