// TEST_GAMES=1 lists and checks, 2 also starts jupiter.xex, 4 tries the readers on made-up files.
// TEST_GAMES=4: the readers against the files of tests/games_samples.mjs, in Xenia
static void samples()
{
    Facts f; Png i = { NULL, 0 }; bool ok = readPackage("game:\\media\\samples\\pack.bin", f, &i); sys::logf("SAMPLE package %d type %x title %08x version %08x disc %u/%u [%s] [%s] picture %u\n", ok, f.type, f.title, f.version, f.disc, f.discs, f.name, f.titleName, i.size); i.drop();
    ok = readOriginal("game:\\media\\samples\\old.bin", f, &i); sys::logf("SAMPLE original %d title %08x [%s] picture %u\n", ok, f.title, f.name, i.size);
    if (i.size) { const ULONGLONG c = hash(i.bytes, i.size); sys::logf("SAMPLE original picture %08x%08x\n", (DWORD)(c >> 32), (DWORD)c); } i.drop();
    static const char* const n[] = { "raw", "basic", "lzx", "enc_basic", "enc_lzx" };
    for (int k = 0; k < 5; k++) { char p[80]; sprintf_s(p, "game:\\media\\samples\\%s.bin", n[k]); Resource r; ok = readProgram(p, f, &r); const DWORD t = GetTickCount(); int steps = 0, s = 0; if (unpacker.begin(p, r)) { do { s = unpacker.step(); steps++; } while (!s); if (s > 0) readResource(unpacker.out, unpacker.r.size, f, &i); unpacker.finish(); } sys::logf("SAMPLE %s %d title %08x packing %u resource %x+%x, result %d in %d steps %u ms [%s] picture %u\n", n[k], ok, f.title, r.packing, r.at, r.size, s, steps, GetTickCount() - t, f.name, i.size); i.drop(); }
    Facts z; Resource r; ok = readProgram("game:\\jupiter.xex", z, &r); sys::logf("SAMPLE encrypted %d title %08x resource %u\n", ok, z.title, r.size); sys::logf("FOREIGN %d %d %d %d %d\n", foreign("PRISM_1F6E1BFD"), foreign("prism_1f"), foreign("PRSMx"), foreign("PRISMATIC"), foreign("Prism"));
}

static void test()
{
    DWORD worst = 0, slices = 0; const DWORD begin = GetTickCount(); sys::logf("GAMES cache gave %d games, %d updates\n", count, updateCount);
    for (bool more = true; more;) { const DWORD t = GetTickCount(); more = work(SLICE); const DWORD ms = GetTickCount() - t; slices++; if (ms > worst) worst = ms; if (ms > 200) sys::logf("GAMES slow slice %u ms, next job %d %s\n", ms, jobCount ? jobs[jobCount - 1].op : -1, jobCount ? jobs[jobCount - 1].path : ""); }
    sys::logf("GAMES all work %u ms in %u slices, worst %u ms; %d played, disc %u %08x %s\n", GetTickCount() - begin, slices, worst, playedCount, disc.media, disc.title, disc.name);
    for (int i = 0; i < count; i++) { const Game& g = *list[i]; char f[260]; friendly(g.path, f, sizeof f); sys::logf("GAME %s | header [%s] shared [%s] played [%s] folder [%s] | type %x title %08x media %08x version %08x disc %u/%u | %I64u bytes sized %u hidden %u icon %u flags %08x | %s\n", g.name(), g.facts.name, g.shared, playedName(g.facts.title), g.folder, g.type, g.facts.title, g.facts.media, g.facts.version, g.facts.disc, g.facts.discs, g.size, g.sized, g.hidden, g.icon.size, g.type ? g.content.flags() : 0, f); sys::logf("   picture %d first bytes %08x\n", picture(g), g.icon.bytes ? *(DWORD*)(g.icon.bytes + 16) : 0); }
    for (int i = 0; i < updateCount; i++) sys::logf("UPDATE title %08x media %08x version %08x\n", updates[i].title, updates[i].media, updates[i].version);
    char d[260]; static const char* const paths[] = { "HDD:\\Games", "e:\\Homebrew\\Jupiter\\jupiter.xex", "DEVKIT:\\x", "game:\\jupiter.xex", "nowhere:\\x", "\\Device\\Mass0\\a.xex" }; for (int i = 0; i < 6; i++) { char f[260] = ""; const bool k = devicePath(paths[i], d, sizeof d); if (k) friendly(d, f, sizeof f); sys::logf("PATH %s -> %d %s -> %s\n", paths[i], k, k ? d : "", f); }
    { static shell::Page p; p.rows = new shell::Row[shell::MAX_ROWS]; int shown = 0; for (int i = 0; i < count && shown < 4; i++) { if (list[i]->hidden) continue; shown++; p.kind = DETAILS; p.data = list[i]->key; p.count = 0; details(p); sys::logf("DETAILS %s\n", p.title); for (int k = 0; k < p.count; k++) sys::logf("   %s | %s\n", p.rows[k].name, p.rows[k].detail); } }
    for (int i = 0; i < count; i++) if (list[i]->type == T_DEMO) { char s[260]; arcadeImage(*list[i], s, sizeof s); sys::logf("IMAGE of %s: %s, device found %d\n", list[i]->name(), s, refreshDevice(*list[i])); break; }
    sys::logf("ALLOWED own folder %d, root %d, game %d\n", allowed("\\Device\\Harddisk0\\Partition1\\DEVKIT\\Homebrew"), allowed("\\Device\\Harddisk0\\Partition1\\Games"), allowed("\\Device\\Harddisk0\\Partition1\\Games\\Pure"));
    startXex("HDD:\\Games\\no such game\\default.xex"); startXex("nowhere:\\a.xex"); startXex(GAMES_DATA "folders.txt");
    { Game g; ZeroMemory(&g, sizeof g); strcpy_s(g.facts.name, "Made-up demo"); g.type = T_DEMO; g.homebrew = 1; g.seen = 1; list[count++] = &g; sift(); sys::logf("HOMEBREW demo hidden %d, in Demos %d\n", g.hidden, inGroup(g, DEMOS)); count--; dirty = false; }
#if TEST_GAMES == 2
    if (startXex("E:\\Homebrew\\Jupiter\\jupiter.xex") == shell::AWAY) { sys::logf("AWAY\n"); shell::leaving = 1; Sleep(20000); sys::logf("still here after 20 s\n"); }
#endif
    sys::logf("GAMES test done\n");
}
// TEST_GAMES=5: a made-up library, to look at the pages in Xenia
static void pretend()
{
    static const struct { const char* name; DWORD type, title; int gb, days; } k[] = { { "Hollow Orbit", 0, 0x58410901, 6, 1 }, { "The Ninth Silence", 0, 0x58410902, 7, 3 }, { "Ashfall Protocol", T_DEMAND, 0x58410903, 5, 0 }, { "Last Light Brigade", T_ARCADE, 0x58410904, 1, 9 }, { "Iron Communion", 0, 0x58410905, 8, 60 }, { "Zero Harbour", T_DEMO, 0x58410906, 1, -1 }, { "Brass Lantern: The Long Way Home Collection", T_INDIE, 0x58410907, 1, 400 }, { "Quiet Engine", T_DISC, 0x58410908, 7, -1 } };
    if (!played) played = new Played[1000]; SYSTEMTIME st; GetSystemTime(&st); FILETIME now; SystemTimeToFileTime(&st, &now); const ULONGLONG n = (ULONGLONG)now.dwHighDateTime << 32 | now.dwLowDateTime; complete = true; Facts f; Png icon = { NULL, 0 }; readPackage("game:\\media\\samples\\pack.bin", f, &icon);
    for (int i = 0; i < 8; i++) { Game* g = new Game; ZeroMemory(g, sizeof *g); g->type = k[i].type; g->facts.title = k[i].title; strcpy_s(g->facts.name, k[i].name); g->size = (ULONGLONG)k[i].gb << 30; g->sized = i != 1; g->seen = 1; if (i & 1) g->icon.set(icon.bytes, icon.size); if (i == 4) g->facts.disc = 1, g->facts.discs = 2; sprintf_s(g->path, "\\Device\\Harddisk0\\Partition1\\Games\\%s\\default.xex", k[i].name); g->key = hash(g->path); list[count++] = g;
        if (k[i].days >= 0) { Played& p = played[playedCount++]; ZeroMemory(&p, sizeof p); p.title = k[i].title; p.achievements = 50; p.earned = 12; p.points = 1000; p.pointsEarned = 230; const ULONGLONG t = n - k[i].days * 864000000000ULL; p.last.dwHighDateTime = (DWORD)(t >> 32); p.last.dwLowDateTime = (DWORD)t; } }
    disc.media = 1; disc.title = 0x58410908; strcpy_s(disc.name, "Quiet Engine"); lastScan = GetTickCount(); serial++; GetLocalTime(&st);
}
