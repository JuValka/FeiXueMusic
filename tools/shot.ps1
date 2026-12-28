Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;using System.Runtime.InteropServices;
public class Win32 {
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int c);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags);
  [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int cx, int cy, uint flags);
  public struct RECT { public int Left, Top, Right, Bottom; }
}
"@

$env:Path = "E:\Development\ProjectCXX\3rdparty\Qt\6.8.3\mingw_64\bin;E:\Development\ProjectCXX\3rdparty\Qt\Tools\mingw1310_64\bin;" + $env:Path
$exe = "C:\Users\SW06\Doubao\chats\2026-12-28\new-chat\SolaraQt\build-desktop\appSolaraQt.exe"
$outPng = $args[0]
if (-not $outPng) { $outPng = "C:\Users\SW06\Doubao\chats\2026-12-28\new-chat\SolaraQt\build-desktop\shot.png" }
$waitSec = 6
if ($args.Count -gt 1) { $waitSec = [int]$args[1] }

$p = Start-Process -FilePath $exe -PassThru
$hwnd = [IntPtr]::Zero
for ($i = 0; $i -lt 40; $i++) {
    Start-Sleep -Milliseconds 250
    $p.Refresh()
    if ($p.HasExited) { "EXITED early code=$($p.ExitCode)"; break }
    if ($p.MainWindowHandle -ne 0) { $hwnd = $p.MainWindowHandle; break }
}
if ($hwnd -ne [IntPtr]::Zero) {
    [Win32]::ShowWindow($hwnd, 5) | Out-Null
    [Win32]::SetWindowPos($hwnd, [IntPtr](-1), 0, 0, 0, 0, 0x0001 -bor 0x0002) | Out-Null
    [Win32]::SetForegroundWindow($hwnd) | Out-Null
    Start-Sleep -Seconds $waitSec
    $r = New-Object Win32+RECT
    [Win32]::GetWindowRect($hwnd, [ref]$r) | Out-Null
    $w = $r.Right - $r.Left; $h = $r.Bottom - $r.Top
    $bmp = New-Object System.Drawing.Bitmap($w, $h)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.CopyFromScreen($r.Left, $r.Top, 0, 0, $bmp.Size)
    $ok = $true
    
    $bmp.Save($outPng, [System.Drawing.Imaging.ImageFormat]::Png)
    "SAVED $outPng ${w}x${h} print=$ok"
    $g.Dispose(); $bmp.Dispose()
    [Win32]::SetWindowPos($hwnd, [IntPtr](-2), 0, 0, 0, 0, 0x0001 -bor 0x0002) | Out-Null
}
if (-not $p.HasExited) { $p.CloseMainWindow() | Out-Null; Start-Sleep -Milliseconds 600; if (-not $p.HasExited) { $p.Kill() } }

