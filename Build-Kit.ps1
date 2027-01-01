# Developer release command. End users open the included TrashCanLauncher.exe.
param([switch]$Package,[string]$Version='0.6.3')
$ErrorActionPreference='Stop'
Set-Location -LiteralPath $PSScriptRoot
if($Version -notmatch '^\d+\.\d+\.\d+(-[A-Za-z0-9.-]+)?$'){throw 'Invalid version'}
$fx=Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319'
$python=Join-Path $PSScriptRoot '.cache/python.zip'
New-Item -Type Directory -Force .cache |Out-Null
if(!(Test-Path -LiteralPath $python)){
    Invoke-WebRequest -UseBasicParsing 'https://www.python.org/ftp/python/3.13.15/python-3.13.15-embed-amd64.zip' -OutFile $python
}
if((Get-FileHash $python).Hash -ne 'D1F04D990AEE1253D8569E8E5104E30FA9F5FA830899F14843448872D936A2CF'){
    throw 'Python archive failed verification'
}
$refs=@('WPF\PresentationCore','WPF\PresentationFramework','WPF\WindowsBase','System.Xaml','System.Windows.Forms','System.IO.Compression','System.IO.Compression.FileSystem')|ForEach-Object{"/r:$fx\$_.dll"}
$refs+="/r:$fx\System.Web.Extensions.dll"
$code=@('Launcher','Setup','Display','Controls','Devices','Settings','Editions','Saves','RecompLauncher','Report')|ForEach-Object{"launcher\$_.cs"}
$scripts=@('play.ps1','smoke.ps1','av-options.ps1','prepare-shaders.ps1')|ForEach-Object{"/resource:$_,$_"}
$scripts+='/resource:launcher\pso_history.py,pso_history.py'
$scripts+='/resource:THIRD_PARTY.md,THIRD_PARTY.md'
$icon=Join-Path $PSScriptRoot '.cache/trashcan.ico'
& .\src\app_icon.ps1 .\src\trashcan.png $icon
& "$fx\csc.exe" "/win32icon:$icon" /resource:src\trashcan.png,trashcan.png /nologo /t:winexe /platform:x64 /optimize+ /codepage:65001 /out:TrashCanLauncher.exe @refs @code @scripts "/resource:$python,python.zip" /resource:launcher\Window.xaml,Window.xaml /resource:src\display_rates.inc,display_rates.inc /resource:src\control_layout.inc,control_layout.inc
if($LASTEXITCODE){throw 'Launcher build failed'}
$Version|Set-Content revision.txt -Encoding ASCII
if(!$Package){return}
if(git status --porcelain --untracked-files=normal){throw 'Commit reviewed source before packaging'}
if($LASTEXITCODE){throw 'A clean source checkout is required'}
$inputs=git ls-tree -r --name-only HEAD
if($LASTEXITCODE -or !$inputs){throw 'No source tree to package'}
foreach($entry in $inputs){
    if($entry -ceq 'src/trashcan.png' -or $entry -ceq 'Verify-Kit.py' -or $entry -ceq 'recomplauncher.json'){continue}
    if($entry -cmatch '^docs/[A-Za-z0-9_.-]+\.md$|^\.github/ISSUE_TEMPLATE/bug\.yml$|^\.github/workflows/reports\.yml$'){continue}
    if($entry -cmatch '^(\.gitignore|\.gitattributes|README\.md|THIRD_PARTY\.md|CHANGELOG\.md|Build-Kit\.ps1|av-options\.ps1|play\.ps1|prepare-shaders\.ps1|smoke\.ps1)$'){continue}
    if($entry -cnotmatch '^(kit|launcher|src)/[a-zA-Z0-9_./-]+\.(py|json|cs|xaml|c|cpp|cmake|h|hlsl|md|txt|ps1|inc|in)$' -or
       $entry -match '(^|/)(ppu_recomp|spu_recomp|tp_codec_.*\.inc|EBOOT|generated|\.local|\.cache|original)'){
        throw "Unexpected tracked file $entry"
    }
}
$dest=Join-Path $PSScriptRoot "TrashCan-$Version-win64.zip"
# Only committed source in the public tree, the clean launcher and version marker.
git archive --format=zip "--output=$dest" HEAD -- README.md CHANGELOG.md THIRD_PARTY.md recomplauncher.json docs kit src ':(exclude)kit/portable.py'
if($LASTEXITCODE){throw 'Release archive failed'}
Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip=[IO.Compression.ZipFile]::Open($dest,'Update')
try {
    foreach($file in 'TrashCanLauncher.exe','revision.txt'){
        [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,"$PSScriptRoot\$file",$file)
    }
    $approved=@{}
    $manifest=Get-Content -LiteralPath kit/portable.json -Raw | ConvertFrom-Json
    foreach($spec in $manifest.PSObject.Properties){
        $name=$spec.Name
        if($name -cnotmatch '^(capstone|cmake|colorama|construct|ninja|tabulate|tqdm)\.whl$|^(libdeflate|llvm-mingw-x64|ps3recomp|sdl)\.zip$'){
            throw "Unexpected portable dependency $name"
        }
        $source=Join-Path $PSScriptRoot ".cache/$name"
        if(!(Test-Path -LiteralPath $source) -or (Get-FileHash -LiteralPath $source).Hash -ne $spec.Value){
            throw "Missing or incorrect portable tool $name. Run kit/portable.py first."
        }
        $approved["tools/$name"]=$true
        [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,$source,"tools/$name",[IO.Compression.CompressionLevel]::NoCompression)
    }
    foreach($item in $zip.Entries){
        if($item.FullName -eq 'TrashCanLauncher.exe' -or $item.FullName -ceq 'src/trashcan.png'){continue}
        if($approved.ContainsKey($item.FullName)){continue}
        if($item.FullName -match '(?i)(^|/)(\.local|\.tools|\.cache|probe|original|build-probe|generated)(/|$)|\.(exe|bin|elf|dll|sdat|rap|pkg|self|sprx|png|ico|ini|pdb|zip|dat|map|log)$'){
            throw "Unexpected release entry $($item.FullName)"
        }
    }
}finally{$zip.Dispose()}
$hash=(Get-FileHash $dest).Hash.ToLowerInvariant()
"$hash  $([IO.Path]::GetFileName($dest))"|Set-Content "$dest.sha256" -Encoding ascii
Write-Output "Created $dest"
