# Controls only the DOSBox window started from this folder.
#   emu.ps1 shot name.png | keys "enter wait:500 space hold:up:800"
param([string]$cmd, [string]$arg)
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$p = Get-Process dosbox -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$root\*" -and $_.MainWindowHandle -ne 0 } | Select-Object -First 1
if (-not $p) { Write-Output 'DOSBox from this folder is not running'; exit 1 }
Add-Type -ReferencedAssemblies System.Drawing @'
using System; using System.Drawing; using System.Runtime.InteropServices;
public static class Emu {
  [StructLayout(LayoutKind.Sequential)] public struct R { public int L, T, Ri, B; }
  [DllImport("user32.dll")] static extern bool GetClientRect(IntPtr h, out R r);
  [DllImport("user32.dll")] static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f);
  [DllImport("user32.dll")] static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] static extern uint MapVirtualKey(uint c, uint t);
  public static void Shot(IntPtr h, string f) { SetProcessDPIAware(); R r; GetClientRect(h, out r);
    using (var b = new Bitmap(r.Ri, r.B)) { using (var g = Graphics.FromImage(b)) { var dc = g.GetHdc(); PrintWindow(h, dc, 3); g.ReleaseHdc(dc); } b.Save(f); } }
  public static void Key(IntPtr h, uint vk, bool ext, bool down) { uint sc = MapVirtualKey(vk, 0);
    long l = 1 | ((long)sc << 16) | (ext ? 1L << 24 : 0) | (down ? 0 : 3L << 30);
    PostMessage(h, down ? 0x100u : 0x101u, (IntPtr)vk, (IntPtr)l); }
}
'@
$h = $p.MainWindowHandle
if ($cmd -eq 'shot') { [Emu]::Shot($h, (Join-Path "$root\capture" $arg)); Write-Output "$($p.MainWindowTitle)"; exit 0 }
$names = @{ enter=13; esc=27; space=32; up=38; down=40; left=37; right=39; tab=9; back=8; plus=187; minus=189; shift=16; ctrl=17; f1=112; f2=113; f3=114; f4=115; f5=116; f6=117; f7=118; f8=119; f9=120; f10=121 }
foreach ($t in $arg -split ' ') {
  $a = $t -split ':'
  if ($a[0] -eq 'wait') { Start-Sleep -Milliseconds ([int]$a[1]); continue }
  $ms = 90; $k = $a[0]
  if ($k -eq 'hold') { $k = $a[1]; $ms = [int]$a[2] }
  $vk = if ($names.ContainsKey($k)) { $names[$k] } else { [int][char]$k.ToUpper() }
  $ext = $vk -ge 37 -and $vk -le 40
  [Emu]::Key($h, $vk, $ext, $true); Start-Sleep -Milliseconds $ms; [Emu]::Key($h, $vk, $ext, $false); Start-Sleep -Milliseconds 120
}
