# Sends hotkeys to the game window from the interactive desktop session. PostMessage is used instead of SendKeys so it
# also works for the game's borderless window (which has no title/MainWindowHandle).
# Usage: hotkey.ps1 [-Sequence "20:F8;23:DOWN;25:RIGHT"] [-Process HitmanContracts]
param(
    [string]$Sequence = "20:F8;23:DOWN;25:RIGHT",
    [string]$Process = "HitmanContracts"
)
Add-Type @"
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
public class HotKeyWin {
  public delegate bool EnumProc(IntPtr hWnd, IntPtr lParam);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr lParam);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint pid);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hWnd);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hWnd);
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr hWnd, int cmd);
  [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
  public static List<IntPtr> Windows(uint wanted) {
    var list = new List<IntPtr>();
    EnumWindows((h, l) => { uint pid; GetWindowThreadProcessId(h, out pid); if (pid == wanted && IsWindowVisible(h)) list.Add(h); return true; }, IntPtr.Zero);
    return list;
  }
}
"@
$vk = @{ F1=0x70; F2=0x71; F3=0x72; F4=0x73; F5=0x74; F6=0x75; F7=0x76; F8=0x77; F9=0x78; F10=0x79; F11=0x7A; F12=0x7B;
         UP=0x26; DOWN=0x28; LEFT=0x25; RIGHT=0x27; ESC=0x1B; RETURN=0x0D; SPACE=0x20; PRIOR=0x21; NEXT=0x22 }
$log = "C:\ReContracts\hotkey.log"
Add-Content $log "start $Sequence"
$start = Get-Date
foreach ($step in $Sequence.Split(';')) {
    if (-not $step) { continue }
    $at, $key = $step.Split(':', 2)
    $target = $start.AddSeconds([double]$at)
    while ((Get-Date) -lt $target) { Start-Sleep -Milliseconds 200 }
    $p = Get-Process $Process -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $p) { Add-Content $log "no $Process"; break }
    $windows = [HotKeyWin]::Windows([uint32]$p.Id)
    $code = $vk[$key.ToUpper()]
    if (-not $code) { Add-Content $log "unknown key $key"; continue }
    if ($windows.Count -gt 0) {
        [HotKeyWin]::ShowWindow($windows[0], 9) | Out-Null
        [HotKeyWin]::SetForegroundWindow($windows[0]) | Out-Null
        Start-Sleep -Milliseconds 300
    }
    if ($key.ToUpper() -in @('ESC','RETURN','UP','DOWN','LEFT','RIGHT')) {
        [HotKeyWin]::keybd_event([byte]$code, 0, 0, [UIntPtr]::Zero)
        Start-Sleep -Milliseconds 60
        [HotKeyWin]::keybd_event([byte]$code, 0, 2, [UIntPtr]::Zero)
    } else {
        foreach ($h in $windows) {
            [HotKeyWin]::PostMessage($h, 0x0100, [IntPtr]$code, [IntPtr]0) | Out-Null
            Start-Sleep -Milliseconds 40
            [HotKeyWin]::PostMessage($h, 0x0101, [IntPtr]$code, [IntPtr]0) | Out-Null
        }
    }
    Add-Content $log "$key at $([int]((Get-Date) - $start).TotalSeconds)s -> $($windows.Count) windows"
}
