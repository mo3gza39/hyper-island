param([Parameter(Mandatory)][string]$Out, [string]$LogoPng)
Add-Type -AssemblyName System.Drawing
New-Item -ItemType Directory -Force (Split-Path $Out) | Out-Null
function New-Frame([int]$s) {
  $bmp = [System.Drawing.Bitmap]::new($s, $s, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
  $g = [System.Drawing.Graphics]::FromImage($bmp); $g.SmoothingMode = 'AntiAlias'
  $h = [int]($s * 0.46); $y = [int](($s - $h) / 2)
  $p = [System.Drawing.Drawing2D.GraphicsPath]::new()
  $p.AddArc(1, $y, $h, $h, 90, 180); $p.AddArc($s - 1 - $h, $y, $h, $h, 270, 180); $p.CloseFigure()
  $g.FillPath([System.Drawing.SolidBrush]::new([System.Drawing.Color]::FromArgb(255, 18, 18, 22)), $p)
  $g.DrawPath([System.Drawing.Pen]::new([System.Drawing.Color]::FromArgb(150, 255, 255, 255), [single][Math]::Max(1, $s / 40)), $p)
  $g.FillEllipse([System.Drawing.SolidBrush]::new([System.Drawing.Color]::FromArgb(230, 10, 132, 255)), [int]($s*.2), [int]($s*.44), [int]($s*.12), [int]($s*.12))
  $g.Dispose(); $bmp
}
function PngBytes($bmp) { $ms = [IO.MemoryStream]::new(); $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png); $ms.ToArray() }
function BmpDibBytes($bmp) {
  # ICO entries below 256px must be BMP DIBs, not PNG: the resource compiler
  # rejects PNG data there with RC2176 ("old DIB"). DIB = BMP without the
  # 14-byte file header, biHeight doubled, plus a zeroed 1bpp AND mask.
  $ms = [IO.MemoryStream]::new(); $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Bmp); $b = $ms.ToArray()
  $dib = New-Object byte[] ($b.Length - 14); [Array]::Copy($b, 14, $dib, 0, $dib.Length)
  $hgt = [BitConverter]::ToInt32($dib, 8); [Array]::Copy([BitConverter]::GetBytes($hgt * 2), 0, $dib, 8, 4)
  $rowBytes = [int]([Math]::Ceiling($bmp.Width / 32.0) * 4); $mask = New-Object byte[] ($rowBytes * $bmp.Height)
  $out = [IO.MemoryStream]::new(); $out.Write($dib, 0, $dib.Length); $out.Write($mask, 0, $mask.Length); $out.ToArray()
}
$sizes = 16, 32, 48, 256
$imgs = $sizes | ForEach-Object { $f = New-Frame $_; if ($_ -ge 256) { ,(PngBytes $f) } else { ,(BmpDibBytes $f) } }
$ms = [IO.MemoryStream]::new(); $w = [IO.BinaryWriter]::new($ms)
$w.Write([uint16]0); $w.Write([uint16]1); $w.Write([uint16]$sizes.Count)
$off = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) {
  $s = $sizes[$i]; $b = if ($s -ge 256) { 0 } else { $s }
  $w.Write([byte]$b); $w.Write([byte]$b); $w.Write([byte]0); $w.Write([byte]0)
  $w.Write([uint16]1); $w.Write([uint16]32); $w.Write([uint32]$imgs[$i].Length); $w.Write([uint32]$off)
  $off += $imgs[$i].Length }
foreach ($i in $imgs) { $w.Write($i) }
[IO.File]::WriteAllBytes($Out, $ms.ToArray())
if ($LogoPng) { [IO.File]::WriteAllBytes($LogoPng, (PngBytes (New-Frame 150))) }
