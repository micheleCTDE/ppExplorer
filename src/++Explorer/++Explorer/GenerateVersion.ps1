# Generates Version.h from Version.h.tmpl using git.
# Version string format: <commit count> (<8-digit short hash>)
param(
    [Parameter(Mandatory = $true)][string]$RepoDir,
    [Parameter(Mandatory = $true)][string]$Template,
    [Parameter(Mandatory = $true)][string]$Output
)

$ErrorActionPreference = 'Stop'

$count = (& git -C $RepoDir rev-list --count HEAD)
if ($LASTEXITCODE -ne 0) { throw "git rev-list failed in '$RepoDir'" }

$hash = (& git -C $RepoDir rev-parse --short=8 HEAD)
if ($LASTEXITCODE -ne 0) { throw "git rev-parse failed in '$RepoDir'" }

$shallow = (& git -C $RepoDir rev-parse --is-shallow-repository)
if ($shallow -eq 'true') {
    Write-Warning 'Shallow clone detected: the commit count will be wrong. Fetch full history.'
}

$version   = "$count ($hash)"
$buildTime = Get-Date -Format 'dd/MM/yyyy HH:mm:ss'
$copyrightYear = Get-Date -Format 'yyyy'

$text = Get-Content -Path $Template -Raw
$text = $text.Replace('@BUILD_NUMBER@', $count).Replace('@VERSION_STRING@', $version).Replace('@BUILD_TIME@', $buildTime).Replace('@COPYRIGHT_YEAR@', $copyrightYear)
Set-Content -Path $Output -Value $text -Encoding ascii
