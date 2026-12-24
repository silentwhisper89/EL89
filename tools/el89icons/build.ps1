$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $root
$csc = 'C:\Windows\Microsoft.NET\Framework64\v4.0.30319\csc.exe'
$argsList = @(
    '/nologo',
    '/target:winexe',
    '/codepage:65001',
    '/out:EL89IconPackTool.exe',
    '/r:System.dll',
    '/r:System.Drawing.dll',
    '/r:System.Windows.Forms.dll'
)
Get-ChildItem -LiteralPath (Join-Path $root 'resources') -Filter '*.png' | Sort-Object Name | ForEach-Object {
    $argsList += ('/resource:{0},EL89IconPackTool.{1}' -f $_.FullName, $_.Name)
}
$argsList += (Join-Path $root 'IconPackTool.cs')
& $csc @argsList
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
Write-Host "Built $root\EL89IconPackTool.exe"
