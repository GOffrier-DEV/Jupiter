# Starts a new plugin: .\new-plugin.ps1 MyPlugin -Author "Your name" [-Licence MIT] [-In C:\code]
param([Parameter(Mandatory)][ValidatePattern('^[A-Za-z0-9_-]{1,32}$')][string]$Name, [Parameter(Mandatory)][string]$Author, [string]$Licence = 'GPL-2.0-or-later', [string]$In = (Get-Location).Path)
$ErrorActionPreference = 'Stop'; $to = Join-Path $In $Name; if (Test-Path $to) { throw "$to exists already" }; New-Item -ItemType Directory $to | Out-Null
$q = { param($s) $s.Replace('\', '\\').Replace('"', '\"') }
Set-Content "$to\$Name.cpp" -Encoding ascii -Value @"
#include "jupiter_plugin.h"
JUPITER_PLUGIN("$Name", "0.1", "$(& $q $Author)", "$(& $q $Licence)", "What it does, in one line")

static void fill(JupiterView* v, void*)                                 // the rows of the page
{
    strcpy_s(v->a, "Select");
    jupiter::add(v, "First row", "Shown while the row is chosen")->id = 1;
}
static int act(const JupiterView* v, const JupiterRow* row, WORD button, void*)   // A, X or Y on a row
{
    if (row && row->id == 1 && button == JUPITER_A) jupiter::toast("It works");
    return JUPITER_STAY;
}

static bool start() { return jupiter::page(JUPITER_HOMEBREW, "$Name", fill, act); }
static void stop() {}
"@
"$to\$Name.cpp is ready. Build it with: $PSScriptRoot\build-plugin.ps1 $to"
