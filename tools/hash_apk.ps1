param([Parameter(Mandatory=$true)][string]$Path)
Get-FileHash -Algorithm SHA256 -Path $Path | Format-List
(Get-Item $Path).Length
