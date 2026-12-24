$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $root
$csc = 'C:\Windows\Microsoft.NET\Framework64\v4.0.30319\csc.exe'
$argsList = @(
    '/nologo',
    '/target:winexe',
    '/codepage:65001',
    '/out:EL89StatusPackTool.exe',
    '/r:System.dll',
    '/r:System.Drawing.dll',
    '/r:System.Windows.Forms.dll'
)
Get-ChildItem -LiteralPath (Join-Path $root 'status-resources') -Filter '*.png' | Sort-Object Name | ForEach-Object {
    $argsList += ('/resource:{0},EL89StatusPackTool.{1}' -f $_.FullName, $_.Name)
}
$argsList += (Join-Path $root 'StatusPackTool.cs')
& $csc @argsList
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
Write-Host "Built $root\EL89StatusPackTool.exe"
