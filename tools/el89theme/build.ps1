$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $root
$csc = 'C:\Windows\Microsoft.NET\Framework64\v4.0.30319\csc.exe'
$argsList = @(
    '/nologo',
    '/target:winexe',
    '/codepage:65001',
    '/optimize+',
    '/out:EL89ThemeTool.exe',
    '/r:System.dll',
    '/r:System.Core.dll',
    '/r:System.Drawing.dll',
    '/r:System.Windows.Forms.dll',
    '/r:System.IO.Compression.dll',
    '/r:System.IO.Compression.FileSystem.dll',
    '/r:System.Xml.dll',
    'EL89ThemeTool.cs'
)
& $csc @argsList
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
Write-Host "Built $root\EL89ThemeTool.exe"
