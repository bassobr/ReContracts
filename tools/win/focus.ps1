# Brings the game's window (process $args[0], default HitmanContracts) to the foreground (restored), from the session
# it runs in: a game started while another window has the focus (or after the device woke up) stays in the background
# and barely runs.
Add-Type -Name Win -Namespace Native -MemberDefinition '[DllImport("user32.dll")] public static extern bool ShowWindow(System.IntPtr h, int c); [DllImport("user32.dll")] public static extern bool SetForegroundWindow(System.IntPtr h);'
$name = if ($args[0]) { $args[0] } else { "HitmanContracts" }
for ($i = 0; $i -lt 30; $i++) {
  $g = Get-Process $name -ErrorAction SilentlyContinue
  if ($g -and $g.MainWindowHandle -ne 0) {
    [Native.Win]::ShowWindow($g.MainWindowHandle, 9) | Out-Null  # (SW_RESTORE)
    (New-Object -ComObject WScript.Shell).AppActivate($g.Id) | Out-Null
    [Native.Win]::SetForegroundWindow($g.MainWindowHandle) | Out-Null
  }
  Start-Sleep 2
}
