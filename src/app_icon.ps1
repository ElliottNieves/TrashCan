# Build the Windows icon from the project's original artwork.
param([Parameter(Mandatory)][string]$InputPng, [Parameter(Mandatory)][string]$OutputIco)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
$source=[Drawing.Bitmap]::new($InputPng)
try {
    if($source.Width -ne $source.Height){throw 'Expected square artwork'}
    $sizes=16,20,24,32,40,48,64,128,256
    $images=@()
    foreach($size in $sizes){
        $bitmap=[Drawing.Bitmap]::new($size,$size)
        $g=[Drawing.Graphics]::FromImage($bitmap)
        $stream=[IO.MemoryStream]::new()
        try {
            $g.InterpolationMode=[Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
            $g.PixelOffsetMode=[Drawing.Drawing2D.PixelOffsetMode]::Half
            $g.DrawImage($source,[Drawing.Rectangle]::new(0,0,$size,$size),0,0,$source.Width,$source.Height,[Drawing.GraphicsUnit]::Pixel)
            $bitmap.Save($stream,[Drawing.Imaging.ImageFormat]::Png)
            $images+=,$stream.ToArray()
        } finally {$g.Dispose();$bitmap.Dispose();$stream.Dispose()}
    }
} finally {$source.Dispose()}
$writer=[IO.BinaryWriter]::new([IO.File]::Create($OutputIco))
try {
    $writer.Write([uint16]0)
    $writer.Write([uint16]1)
    $writer.Write([uint16]$sizes.Count)
    $offset=6+16*$sizes.Count
    for($i=0;$i -lt $sizes.Count;$i++){
        $edge=[byte]($sizes[$i] % 256)
        $writer.Write([byte[]]@($edge,$edge,0,0))
        $writer.Write([uint16]1)
        $writer.Write([uint16]32)
        $writer.Write([uint32]$images[$i].Length)
        $writer.Write([uint32]$offset)
        $offset+=$images[$i].Length
    }
    foreach($bytes in $images){$writer.Write([byte[]]$bytes)}
} finally {$writer.Dispose()}
