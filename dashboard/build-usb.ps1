# SPDX-License-Identifier: GPL-3.0-only
# Build from Windows PowerShell with the .NET Framework compiler included in Windows.
$ErrorActionPreference = 'Stop'
$dist = Join-Path (Split-Path $PSScriptRoot -Parent) 'dist'
[void][IO.Directory]::CreateDirectory($dist)
$compiler = Join-Path $env:WINDIR 'Microsoft.NET\Framework\v4.0.30319\csc.exe'
$utf8 = [Text.UTF8Encoding]::new($false)
$page = Join-Path $dist 'MiniR1-USB.html'
$exe = Join-Path $dist 'MiniR1-USB.exe'
$source = Join-Path $PSScriptRoot 'UsbLauncher.cs'

# Use the same instruments and protocol as the firmware project, always on USB.
$html = [IO.File]::ReadAllText((Join-Path $PSScriptRoot 'index.html'), $utf8)
$switch = "const onBoard=location.hostname==='192.168.4.1';"
if (!$html.Contains($switch) -or !$html.Contains('<meta charset="utf-8">')) {
    throw 'Dashboard startup changed. Check the USB build before packaging.'
}
$html = $html.Replace($switch, 'const onBoard=false;')
$html = $html.Replace('<meta charset="utf-8">', '<meta charset="utf-8"><meta http-equiv="Content-Security-Policy" content="connect-src ''none''">')
$html = $html -replace '<title>.*?</title>', '<title>Mini R1 USB | Flight console</title>'
$html = $html.Replace('Connect a Mini R1 over USB using Chrome or Edge.', 'Click Connect USB and select the Espressif device. Close other serial monitors first.')
[IO.File]::WriteAllText($page, $html, $utf8)

# Draw the dashboard's wing mark into a Windows icon.
Add-Type -AssemblyName System.Drawing
$icon = Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString() + '.ico')
$bitmap = [Drawing.Bitmap]::new(192,192)
$graphics = [Drawing.Graphics]::FromImage($bitmap)
$pen = [Drawing.Pen]::new([Drawing.Color]::FromArgb(91,225,186),2.8)
$png = [IO.MemoryStream]::new()
try {
    $graphics.SmoothingMode = 'AntiAlias'
    $graphics.ScaleTransform(4,4)
    $graphics.FillEllipse([Drawing.SolidBrush]::new([Drawing.Color]::FromArgb(12,27,41)),0,0,48,48)
    $pen.LineJoin = 'Round'
    $graphics.DrawPolygon($pen,[Drawing.Point[]]@(
        [Drawing.Point]::new(5,17), [Drawing.Point]::new(19,21), [Drawing.Point]::new(24,31),
        [Drawing.Point]::new(29,21), [Drawing.Point]::new(43,17), [Drawing.Point]::new(39,26),
        [Drawing.Point]::new(30,29), [Drawing.Point]::new(24,38), [Drawing.Point]::new(18,29),
        [Drawing.Point]::new(9,26)
    ))
    $graphics.DrawLine($pen,24,9,24,19)
    $graphics.DrawLine($pen,12,12,18,14)
    $graphics.DrawLine($pen,30,14,36,12)
    $bitmap.Save($png,[Drawing.Imaging.ImageFormat]::Png)
    [byte[]]$header = 0,0,1,0,1,0,192,192,0,0,1,0,32,0
    [IO.File]::WriteAllBytes($icon, ($header + [BitConverter]::GetBytes([int]$png.Length) + [BitConverter]::GetBytes(22) + $png.ToArray()))
    & $compiler /nologo /target:winexe /platform:anycpu /optimize+ /reference:System.Windows.Forms.dll "/win32icon:$icon" "/resource:$page,MiniR1.html" "/out:$exe" $source
    if ($LASTEXITCODE -ne 0) { throw 'Could not build the USB console.' }
} finally {
    $png.Dispose()
    $pen.Dispose()
    $graphics.Dispose()
    $bitmap.Dispose()
    [IO.File]::Delete($icon)
}

$manifest = Join-Path $dist 'SHA256SUMS'
$lines = @()
if (Test-Path -LiteralPath $manifest) {
    $lines = @([IO.File]::ReadAllLines($manifest) -notmatch '  MiniR1-USB\.(exe|html)$')
}
foreach ($file in $exe,$page) {
    $lines += (Get-FileHash -LiteralPath $file).Hash.ToLowerInvariant() + '  ' + [IO.Path]::GetFileName($file)
    Write-Output $file
}
[IO.File]::WriteAllLines($manifest, $lines, $utf8)
