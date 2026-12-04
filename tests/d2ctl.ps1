# d2ctl.ps1 - test helper for driving a running Game.exe -w. Windows PowerShell 5.
# Usage:
#   d2ctl.ps1 info                      window handle + client rect
#   d2ctl.ps1 shot <outfile>            game's own PrintScreen (VK_SNAPSHOT posted to the game
#                                       window) -> newest ScreenshotNNN.jpg moved to <outfile>.
#                                       The image is rendered by the game itself, so it only
#                                       ever contains the game's own frame (never the desktop).
#   d2ctl.ps1 click <x> <y> [post]      left click at CLIENT coords. Default: activates the game
#                                       window and uses the real cursor; 'post' = PostMessage only.
#   d2ctl.ps1 key <vk> [post]           key press (virtual-key code, decimal or 0x..)
#   d2ctl.ps1 text <string>             types characters with WM_CHAR
#   d2ctl.ps1 park                      moves the real cursor to the client point (400,590)
#   d2ctl.ps1 move <x> <y>              moves the real cursor to a client point (hover)
#   d2ctl.ps1 hold <x> <y> <ms>         native held left click (posted down / up)
param([string]$cmd, [string]$a1, [string]$a2, [string]$a3)
$ErrorActionPreference = 'Stop'
Add-Type @"
using System; using System.Runtime.InteropServices;
public static class W {
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L,T,R,B; }
  [StructLayout(LayoutKind.Sequential)] public struct PT { public int X,Y; }
  [DllImport("user32.dll")] public static extern IntPtr FindWindow(string c, string t);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref PT p);
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern void mouse_event(uint f, int x, int y, uint d, IntPtr e);
  [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte sc, uint f, IntPtr e);
  [DllImport("user32.dll")] public static extern uint MapVirtualKey(uint c, uint t);
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
}
"@
$gp = Get-Process Game -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowTitle -eq "Diablo II" } | Select-Object -First 1
$h = if ($gp) { $gp.MainWindowHandle } else { [IntPtr]::Zero }
if ($h -eq [IntPtr]::Zero) { Write-Output "no Diablo II window"; exit 2 }
$game = Split-Path -Parent $gp.Path   # the game folder (where the game writes ScreenshotNNN.jpg)
function MkLParam($x, $y) { [IntPtr](($y -shl 16) -bor ($x -band 0xFFFF)) }
function Activate { [void][W]::SetForegroundWindow($h); Start-Sleep -Milliseconds 150 }
function ToScreen($x, $y) { $p = New-Object W+PT; $p.X = $x; $p.Y = $y; [void][W]::ClientToScreen($h, [ref]$p); $p }
switch ($cmd) {
  'info' { $r = New-Object W+RECT; [void][W]::GetClientRect($h, [ref]$r); $p = ToScreen 0 0
           Write-Output ("hwnd={0:X8} client={1}x{2} at screen ({3},{4}) foreground={5}" -f [int64]$h, $r.R, $r.B, $p.X, $p.Y, ([W]::GetForegroundWindow() -eq $h)) }
  'shot' {
    $before = @(Get-ChildItem -Path $game -Filter 'Screenshot*.jpg' | ForEach-Object Name)
    [void][W]::PostMessage($h, 0x100, [IntPtr]0x2C, [IntPtr]0x01370001)
    [void][W]::PostMessage($h, 0x101, [IntPtr]0x2C, [IntPtr]0xC1370001)
    for ($i = 0; $i -lt 40; $i++) {
      Start-Sleep -Milliseconds 250
      $new = Get-ChildItem -Path $game -Filter 'Screenshot*.jpg' | Where-Object { $before -notcontains $_.Name }
      if ($new) { Start-Sleep -Milliseconds 400; Move-Item -Force $new[0].FullName $a1; Write-Output "saved $a1"; exit 0 }
    }
    Write-Output "no screenshot appeared"; exit 3 }
  'click' {
    $x = [int]$a1; $y = [int]$a2
    if ($a3 -eq 'post') {
      [void][W]::PostMessage($h, 0x200, [IntPtr]0, (MkLParam $x $y)); Start-Sleep -Milliseconds 50
      [void][W]::PostMessage($h, 0x201, [IntPtr]1, (MkLParam $x $y)); Start-Sleep -Milliseconds 80
      [void][W]::PostMessage($h, 0x202, [IntPtr]0, (MkLParam $x $y))
    } else {
      Activate; $p = ToScreen $x $y; [void][W]::SetCursorPos($p.X, $p.Y); Start-Sleep -Milliseconds 120
      [W]::mouse_event(2, 0, 0, 0, [IntPtr]::Zero); Start-Sleep -Milliseconds 80; [W]::mouse_event(4, 0, 0, 0, [IntPtr]::Zero)
    }
    Write-Output "clicked $x,$y $a3" }
  'key' {
    $vk = [int]$a1; if ($a1 -like '0x*') { $vk = [Convert]::ToInt32($a1.Substring(2), 16) }
    if ($a2 -eq 'post') {
      $sc = [W]::MapVirtualKey($vk, 0)
      [void][W]::PostMessage($h, 0x100, [IntPtr]$vk, [IntPtr](1 -bor ($sc -shl 16))); Start-Sleep -Milliseconds 60
      [void][W]::PostMessage($h, 0x101, [IntPtr]$vk, [IntPtr]([int64](1 -bor ($sc -shl 16)) -bor 0xC0000000))
    } else {
      Activate; [W]::keybd_event([byte]$vk, 0, 0, [IntPtr]::Zero); Start-Sleep -Milliseconds 60; [W]::keybd_event([byte]$vk, 0, 2, [IntPtr]::Zero)
    }
    Write-Output "key $vk $a2" }
  'text' { foreach ($c in $a1.ToCharArray()) { [void][W]::PostMessage($h, 0x102, [IntPtr][int]$c, [IntPtr]1); Start-Sleep -Milliseconds 40 }; Write-Output "typed $a1" }
  'park' { Activate; $p = ToScreen 400 590; [void][W]::SetCursorPos($p.X, $p.Y); Write-Output "cursor parked" }
  'hold' { # native held left click (posted): down at x,y, keep for a3 ms, up - the game itself
           # then issues ClickMap(1 = L-hold) every frame from MouseX/Y (smoothness reference)
           $x = [int]$a1; $y = [int]$a2
           [void][W]::PostMessage($h, 0x200, [IntPtr]0, (MkLParam $x $y)); Start-Sleep -Milliseconds 30
           [void][W]::PostMessage($h, 0x201, [IntPtr]1, (MkLParam $x $y)); Start-Sleep -Milliseconds ([int]$a3)
           [void][W]::PostMessage($h, 0x202, [IntPtr]0, (MkLParam $x $y)); Write-Output "held $x,$y for $a3 ms" }
  'move' { Activate; $p = ToScreen ([int]$a1) ([int]$a2); [void][W]::SetCursorPos($p.X, $p.Y)
           [void][W]::PostMessage($h, 0x200, [IntPtr]0, (MkLParam ([int]$a1) ([int]$a2))); Write-Output "cursor at $a1,$a2" }
  default { Write-Output "unknown command"; exit 1 }
}
