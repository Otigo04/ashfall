<#
.SYNOPSIS  Startet Host (Listen Server) und einen Client als Standalone-Instanzen (M1 Test 8).
.PARAMETER Map  Kartenname (Standard: L_Test_Framework)
.PARAMETER HostX/ClientX/WinY  Fensterposition in Desktop-Koordinaten (auch negativ, fuer einen Zweitmonitor links vom Hauptmonitor).
  UE ignoriert negative -WinX und zentriert dann auf dem Hauptmonitor: darum werden die Fenster (Spiel + -log-Konsole) nach dem Start verschoben.
  Ohne Angabe: Standardposition auf dem Hauptmonitor wie bisher.
#>
param(
  [string]$EnginePath = 'F:\UE5\UE_5.8',
  [string]$Map = '/Game/Ashfall/Maps/L_Test_Framework',
  [Nullable[int]]$HostX = $null,
  [Nullable[int]]$ClientX = $null,
  [int]$WinY = 50
)
$Project = Resolve-Path (Join-Path $PSScriptRoot '..\..\Ashfall.uproject')
$Editor = Join-Path $EnginePath 'Engine\Binaries\Win64\UnrealEditor.exe'

Add-Type @"
using System; using System.Text; using System.Collections.Generic; using System.Runtime.InteropServices;
public class AshfallWin {
  public delegate bool P(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] static extern bool EnumWindows(P p, IntPtr l);
  [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll")] static extern int GetClassName(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] static extern bool MoveWindow(IntPtr h, int x, int y, int w, int hh, bool r);
  [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr h, out RECT r);
  public struct RECT { public int L, T, R, B; }
  // game window at (x, y), its -log console below it
  public static void Place(uint pid, int x, int y) {
    EnumWindows((h, l) => {
      uint p; GetWindowThreadProcessId(h, out p);
      if (p != pid || !IsWindowVisible(h)) return true;
      var sb = new StringBuilder(128); GetClassName(h, sb, 128);
      RECT r; GetWindowRect(h, out r);
      if (sb.ToString() == "UnrealWindow") MoveWindow(h, x, y, r.R - r.L, r.B - r.T, true);
      else if (sb.ToString() == "ConsoleWindowClass") MoveWindow(h, x, y + 600, 980, 520, true);
      return true; }, IntPtr.Zero);
  }
}
"@

function Start-Instance($Arguments, $X) {
  $p = Start-Process $Editor -PassThru -ArgumentList $Arguments
  if ($null -ne $X) {
    for ($i = 0; $i -lt 60 -and $p.MainWindowHandle -eq 0; $i++) { Start-Sleep -Milliseconds 500; $p.Refresh() }
    Start-Sleep -Seconds 2   # the console window appears a moment after the game window
    [AshfallWin]::Place($p.Id, $X, $WinY)
  }
  return $p
}

$hostX = if ($null -ne $HostX) { $HostX } else { 0 }
$clientX = if ($null -ne $ClientX) { $ClientX } else { 970 }
$h = Start-Instance @("`"$Project`"", "$Map`?listen", '-game', '-log', '-windowed', '-ResX=960', '-ResY=540', "-WinX=$hostX", "-WinY=$WinY") $HostX
Start-Sleep -Seconds 20
$c = Start-Instance @("`"$Project`"", '127.0.0.1', '-game', '-log', '-windowed', '-ResX=960', '-ResY=540', "-WinX=$clientX", "-WinY=$WinY") $ClientX
"host PID $($h.Id), client PID $($c.Id)"
