# Preserve generated sources separately from compiled blobs. New play sessions
# contribute on the next launch. Never import anything from benchmark scratch.
$marker=Join-Path $PSScriptRoot '.local\build-edition.txt'
$edition=if(Test-Path -LiteralPath $marker){(Get-Content -Raw -LiteralPath $marker).Trim()}else{'NPUA80247'}
if($edition -notin @('NPUA80247','NPEA00122','NPJA00042','NPHA80058')){throw 'Unknown build edition'}
$root = "$PSScriptRoot\.local\$edition"
$bank = "$root\shader-bank-v2"
$cache = "$root\run\scratch\rsx_shader_cache_v2"
$env:TP_SHADER_BANK = $null
try {
    [void][IO.Directory]::CreateDirectory($bank)
    $env:TP_SHADER_BANK = $bank
    if (![IO.Directory]::Exists($cache)) { return }
    foreach ($item in Get-ChildItem -LiteralPath $cache -File -Filter '*.bin') {
        if ($item.Name -cnotmatch '^[PV]_[0-9A-F]{16}_[0-9A-F]{8}\.bin$' -or
            $item.Length -lt 34 -or $item.Length -gt (32+256KB+4MB) -or
            ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) { continue }
        try {
            $path = Join-Path $bank ($item.BaseName + '.hlsl')
            $raw = [IO.File]::ReadAllBytes($item.FullName)
            $n = [BitConverter]::ToUInt32($raw,12)
            $m = [BitConverter]::ToUInt32($raw,16)
            if ([BitConverter]::ToUInt32($raw,0) -ne 0x43535A59 -or
                [BitConverter]::ToUInt32($raw,4) -ne 2 -or
                [BitConverter]::ToUInt32($raw,8) -ne [int]$item.Name[0] -or
                $n -lt 1 -or $n -gt 256KB -or $m -lt 1 -or $m -gt 4MB -or
                32+$n+$m -ne $raw.Length) { continue }
            $expected = '{0}_{1:X16}_{2:X8}' -f $item.Name[0],[BitConverter]::ToUInt64($raw,24),$n
            if ($expected -cne $item.BaseName) { continue }
            $src = [byte[]]::new($n)
            [Array]::Copy($raw,32,$src,0,[int]$n)
            if ([IO.File]::Exists($path) -and
                [Linq.Enumerable]::SequenceEqual([IO.File]::ReadAllBytes($path),$src)) { continue }
            [IO.File]::WriteAllBytes($path,$src)
        } catch { Write-Warning "Skipping shader $($item.Name) - $_" }
    }
} catch { Write-Warning "Shader preparation unavailable - $_" }
