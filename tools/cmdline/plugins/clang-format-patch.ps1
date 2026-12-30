#!/usr/bin/env pwsh

<#
.SYNOPSIS
    Download the clang-format-patch artifact for a PR and apply it locally.

.EXAMPLE
    pwsh ./tools/cmdline/plugins/clang-format-patch.ps1 3506 [-DryRun]
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory, Position = 0)]
    [string]$Pr,
    [string]$Repo = 'axmolengine/axmol',
    [string]$RepoPath = (Resolve-Path "$PSScriptRoot/../../..").Path,
    [switch]$DryRun
)

$ErrorActionPreference = 'Stop'

$Pr = $Pr.TrimStart('#')
$sha = & gh pr view $Pr --repo $Repo --json headRefOid --jq .headRefOid
if (-not $sha) { throw "PR #$Pr not found." }

# Find the workflow run that uploaded a non-expired clang-format-patch artifact for the PR head commit
$run = & gh api "repos/$Repo/actions/artifacts?name=clang-format-patch&per_page=100" `
    --jq ".artifacts[] | select(.workflow_run.head_sha == `"$sha`" and .expired == false) | .workflow_run.id" |
    Select-Object -First 1
if (-not $run) { throw "No available clang-format-patch artifact for PR #$Pr ($sha)." }

$tmp = Join-Path ([IO.Path]::GetTempPath()) "clang-format-patch-$PID"
try {
    & gh run download $run --repo $Repo --name clang-format-patch --dir $tmp
    if ($LASTEXITCODE -ne 0) { throw 'Failed to download the artifact.' }
    $patch = Join-Path $tmp 'clang-format.patch'

    & git -C $RepoPath apply --check $patch 2>$null
    if ($LASTEXITCODE -ne 0) {
        & git -C $RepoPath apply -R --check $patch 2>$null
        if ($LASTEXITCODE -eq 0) { Write-Host 'Patch is already applied.'; return }
        throw 'Patch does not apply; make sure the local code matches the PR head commit.'
    }
    if ($DryRun) { Write-Host 'DryRun: patch check passed.'; return }

    & git -C $RepoPath apply --verbose $patch
    if ($LASTEXITCODE -ne 0) { throw 'Failed to apply the patch.' }
}
finally {
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
