# Inspect captures after Mogwai has flushed its asynchronous PNG writes.
param([string]$Dir, [datetime]$Started, [bool]$CheckHistory, [switch]$Compare)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

function Get-CapturePath([string]$Name) {
    $file = Get-Item -LiteralPath "$Dir\$Name.Display.dst.0.png"
    if ($file.LastWriteTime -lt $Started) { throw "Stale capture for $Name" }
    return $file.FullName
}

function Measure-LitFraction([string]$Name, [int]$Width = 320, [int]$Height = 180, [int]$StartX = 0, [int]$EndX = $Width) {
    $image = [System.Drawing.Bitmap]::new((Get-CapturePath $Name))
    try {
        if ($image.Width -ne $Width -or $image.Height -ne $Height) { throw "Wrong dimensions for $Name" }
        $lit = 0
        $count = 0
        for ($y = 0; $y -lt $Height; $y += 3) {
            for ($x = $StartX; $x -lt $EndX; $x += 3) {
                if ($image.GetPixel($x, $y).GetBrightness() -gt 0.04) { $lit++ }
                $count++
            }
        }
        return $lit / $count
    } finally {
        $image.Dispose()
    }
}

if ((Measure-LitFraction Preview) -le 0) { throw 'Black preview' }
if (!$CheckHistory) { return }
if ($Compare) {
    foreach ($name in 'Uniform','RIS','Temporal','Spatial','Live','Reference','ReSTIRPT','AreaReSTIR') {
        if ((Measure-LitFraction "Graph-$name") -le 0) { throw "Black preview for $name" }
    }
    if ((Measure-LitFraction Resume) -ne 0) { throw 'Used stale history after switching graphs' }
}

# Independent shader specializations can round a channel differently by one 8-bit level.
function Assert-Similar([string]$First, [string]$Second, [int]$Tolerance) {
    $a = [System.Drawing.Bitmap]::new((Get-CapturePath $First))
    $b = [System.Drawing.Bitmap]::new((Get-CapturePath $Second))
    try {
        if ($a.Size -ne $b.Size) { throw "Different sizes for $First and $Second" }
        for ($y = 0; $y -lt $a.Height; $y++) {
            for ($x = 0; $x -lt $a.Width; $x++) {
                $p = $a.GetPixel($x, $y)
                $q = $b.GetPixel($x, $y)
                if ($p.ToArgb() -eq $q.ToArgb()) { continue }
                foreach ($channel in 'R','G','B') {
                    if ([Math]::Abs($p.$channel - $q.$channel) -gt $Tolerance) {
                        throw "$First differs from $Second at ($x, $y) in $channel"
                    }
                }
            }
        }
    } finally {
        $a.Dispose()
        $b.Dispose()
    }
}

Assert-Similar Uniform SingleRIS 1
Assert-Similar Identical Resize 0
Assert-Similar Different Restored 0
if ((Measure-LitFraction Radius 257 145) -le 0) { throw 'Spatial radius did not change the ray tracing result' }
if ((Measure-LitFraction Different 257 145) -lt 0.1) { throw 'A/B difference is unexpectedly dark' }
if ((Measure-LitFraction Custom 257 145 0 128) -ne 0) { throw 'Custom scale on left ignored' }
if ((Measure-LitFraction Custom 257 145 128 257) -lt 0.1) { throw 'Custom scale leaked to right' }
if ((Measure-LitFraction Reset) -ne 0) { throw 'History leaked across option change' }
if ((Measure-LitFraction Static) -lt 0.99) { throw 'Lost history in a static scene' }
$pan = Measure-LitFraction Pan
if ($pan -lt 0.8 -or $pan -ge 1) { throw 'Unexpected reprojection mask after camera movement' }
if ((Measure-LitFraction MovedProgressive) -ne 0) { throw 'Progressive retained history after movement' }
if ((Measure-LitFraction Resize 257 145) -ne 0) { throw 'History leaked across resize' }
if ((Measure-LitFraction Split 257 145) -lt 0.1) { throw 'Missing split view after resize' }
