// The Guide of the old dashboard, for the Blades looks: guide.xex (folder guide of the sources) puts it in the place of the console's own while the console runs. It is loaded only when such a look is on and
// the files of the old system are in media\guide, which each user makes from their own copy (guide\README.md). It stays while games run; nothing on the console changes for good: after a restart its own Guide is back.
#pragma once
#include "presence.h"
namespace old_guide
{
static bool there() { return GetFileAttributesA("game:\\guide.xex") != 0xffffffff && GetFileAttributesA("game:\\media\\guide\\hud.xex") != 0xffffffff; }
static presence::Load job;
static void load()                                                                       // once in a run; the module works in a thread of its own and waits until nothing of the system is on screen
{
    static bool tried; if (tried) return; tried = true; HANDLE m = NULL; if (!XexGetModuleHandle("guide.xex", &m) && m) { sys::logf("guide: already there\n"); return; } if (!there()) return;
    static char path[260]; if (!games::devicePath("game:\\guide.xex", path, sizeof path)) return; job.path = path; job.result = -1; HANDLE t; DWORD id;   // the console refuses it to a thread of the program: a system thread does it
    if (presence::XexLoadImage && presence::ExCreateThread && presence::ExCreateThread(&t, 0x8000, &id, NULL, presence::bring, &job, 2 | 1 << 28) >= 0) CloseHandle(t); sys::logf("guide: loading %s\n", path);
}
}
