# sheet.ps1 out.png a.png b.png ... : contact sheet, three across, half size
Add-Type -AssemblyName System.Drawing
$dir = Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) 'capture'
$f = $args[1..($args.Count-1)]; $rows = [math]::Ceiling($f.Count/3)
$b = New-Object Drawing.Bitmap 1440, (360*$rows); $g = [Drawing.Graphics]::FromImage($b)
for ($i=0; $i -lt $f.Count; $i++) { $m = [Drawing.Image]::FromFile("$dir\$($f[$i])"); $g.DrawImage($m, 480*($i%3), 360*[math]::Floor($i/3), 480, 360); $m.Dispose() }
$b.Save("$dir\$($args[0])")
