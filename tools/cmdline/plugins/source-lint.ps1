<#
.SYNOPSIS
  Combined source code checks: forbidden C++ wrapper C headers, UTF-8 BOM and
  `using namespace std;` leaking into the global namespace.

.DESCRIPTION
  Check 1 - C++ wrapper C headers (<c*>) forbidden in core engine & community extensions.
  Check 2 - UTF-8 BOM (byte order mark) forbidden in source files.
  Check 3 - `using namespace std;` forbidden in the global namespace. A directive that only
            opens a sub-namespace, such as `using namespace std::string_view_literals;`, is allowed,
            and so is `using namespace std;` inside a namespace or a function body.

  Prints all violations and throws if any are found (for CI failure).
#>

$ErrorActionPreference = 'Stop'

$AX_ROOT = Resolve-Path "$PSScriptRoot/../../.."

# ============================================================
# Check 1: Forbidden C++ wrapper C headers
# ============================================================
function Check-CStdHeaders {
    $searchDirs = @(
        (Join-Path $AX_ROOT "axmol"),
        (Join-Path $AX_ROOT "tests/cpp-tests/Source"),
        (Join-Path $AX_ROOT "tests/live2d-tests/Source"),
        (Join-Path $AX_ROOT "tests/fairygui-tests/Source"),
        (Join-Path $AX_ROOT "tests/lua-tests/Source"),
        (Join-Path $AX_ROOT "tests/unit-tests/Source"),
        (Join-Path $AX_ROOT "templates"),
        (Join-Path $AX_ROOT "extensions")
    )

    $excludePatterns = @(
        [regex]::Escape((Join-Path $AX_ROOT "extensions/spine")),
        [regex]::Escape((Join-Path $AX_ROOT "extensions/Live2D")),
        [regex]::Escape((Join-Path $AX_ROOT "extensions/Effekseer"))
    )

    $fileTypes = @("*.c", "*.cc", "*.cpp", "*.h", "*.hpp", "*.hh", "*.inl", "*.mm", "*.m")

    $cHeaders = @(
        'cassert', 'cctype', 'cerrno', 'cfenv', 'cfloat', 'cinttypes',
        'climits', 'clocale', 'csetjmp', 'csignal',
        'cstdarg', 'cstdint', 'cstdio', 'cstdlib',
        'cstring', 'ctime', 'cuchar', 'cwchar', 'cwctype'
    )

    # Allow whitespace between '#' and 'include' (for example '#    include')
    # as commonly used inside platform/configuration guards.
    $pattern = '(?m)^\s*#\s*include\s+<(' + ($cHeaders -join '|') + ')>'

    $violations = @()

    foreach ($dir in $searchDirs) {
        if (-not (Test-Path $dir)) { continue }
        Get-ChildItem -Path $dir -Recurse -Include $fileTypes | ForEach-Object {
            $file = $_.FullName
            foreach ($ex in $excludePatterns) {
                if ($file -match $ex) { return }
            }
            $content = Get-Content $file -Raw
            if ($content -match $pattern) {
                $violations += $file
                Write-Host "[CSTD] VIOLATION: $file"
            }
        }
    }

    return $violations
}

# ============================================================
# Check 2: UTF-8 BOM
# ============================================================
function Check-BOM {
    $searchDirs = @(
        (Join-Path $AX_ROOT "axmol"),
        (Join-Path $AX_ROOT "tests"),
        (Join-Path $AX_ROOT "templates"),
        (Join-Path $AX_ROOT "extensions")
    )

    $excludePatterns = @(
        [regex]::Escape((Join-Path $AX_ROOT "extensions/spine")),
        [regex]::Escape((Join-Path $AX_ROOT "extensions/Live2D")),
        [regex]::Escape((Join-Path $AX_ROOT "extensions/Effekseer"))
    )

    $fileTypes = @("*.h", "*.cpp", "*.hpp", "*.hh", "*.inl", "*.mm", "*.m", "*.json")

    $bomBytes = [byte[]]@(0xEF, 0xBB, 0xBF)
    $violations = @()

    foreach ($dir in $searchDirs) {
        if (-not (Test-Path $dir)) { continue }
        Get-ChildItem -Path $dir -Recurse -Include $fileTypes | ForEach-Object {
            $file = $_.FullName
            foreach ($ex in $excludePatterns) {
                if ($file -match $ex) { return }
            }
            # Read first 3 raw bytes and compare to UTF-8 BOM
            $stream = [System.IO.File]::OpenRead($file)
            $header = [byte[]]::new(3)
            if ($stream.Read($header, 0, 3) -eq 3) {
                $hasBom = ($header[0] -eq $bomBytes[0]) -and ($header[1] -eq $bomBytes[1]) -and ($header[2] -eq $bomBytes[2])
            } else {
                $hasBom = $false
            }
            $stream.Close()
            if ($hasBom) {
                $violations += $file
                Write-Host "[BOM] VIOLATION: $file"
            }
        }
    }

    return $violations
}

# ============================================================
# Check 3: `using namespace std;` in the global namespace
# ============================================================
function Get-NamespaceMacroOpeners {
    param([string[]]$Dirs)

    $fileTypes   = @("*.h", "*.hpp", "*.hh", "*.inl")
    $defineRegex = '(?m)^[ \t]*#[ \t]*define[ \t]+(?<name>[A-Za-z_][A-Za-z0-9_]*)(?<body>(?:[^\r\n]*\\\r?\n)*[^\r\n]*)'
    $openers     = [System.Collections.Generic.HashSet[string]]::new()

    foreach ($dir in $Dirs) {
        if (-not (Test-Path $dir)) { continue }
        Get-ChildItem -Path $dir -Recurse -Include $fileTypes | ForEach-Object {
            $raw = Get-Content $_.FullName -Raw
            if (($raw -notmatch '#\s*define') -or ($raw -notmatch '\bnamespace\b')) { return }
            foreach ($m in [regex]::Matches($raw, $defineRegex)) {
                $body = $m.Groups['body'].Value
                # A macro opens a namespace block when its body holds a `namespace` followed by a `{`,
                # e.g. `#define NS_FGUI_BEGIN namespace fairygui {`.
                # `#define USING_NS_AX_EXT using namespace ax::ext` has no `{`, so it does not count.
                if (($body -match '\bnamespace\b') -and ($body -match '\{') -and ($body -notmatch ';')) {
                    [void]$openers.Add($m.Groups['name'].Value)
                }
            }
        }
    }

    return $openers
}

function Check-GlobalUsingStd {
    $searchDirs = @(
        (Join-Path $AX_ROOT "axmol"),
        (Join-Path $AX_ROOT "tests/cpp-tests/Source"),
        (Join-Path $AX_ROOT "tests/live2d-tests/Source"),
        (Join-Path $AX_ROOT "tests/fairygui-tests/Source"),
        (Join-Path $AX_ROOT "tests/lua-tests/Source"),
        (Join-Path $AX_ROOT "tests/unit-tests/Source"),
        (Join-Path $AX_ROOT "templates"),
        (Join-Path $AX_ROOT "extensions")
    )

    $excludePatterns = @(
        [regex]::Escape((Join-Path $AX_ROOT "extensions/spine")),
        [regex]::Escape((Join-Path $AX_ROOT "extensions/Live2D")),
        [regex]::Escape((Join-Path $AX_ROOT "extensions/Effekseer"))
    )

    $fileTypes = @("*.c", "*.cc", "*.cpp", "*.h", "*.hpp", "*.hh", "*.inl", "*.mm", "*.m")

    # Only a directive that makes the whole of `std` visible is rejected: `using namespace std;`
    # opens std itself, while `using namespace std::string_view_literals;` opens one sub-namespace.
    $usingStdPattern = '^\s*using\s+namespace\s+(?:::)?\s*std\s*;'

    # Macros such as NS_AX_EXT_BEGIN open a namespace without a literal `{`, so the raw text has to be
    # told about them before brace nesting can be trusted.
    $macroOpeners = Get-NamespaceMacroOpeners $searchDirs
    $macroClosers = [System.Collections.Generic.HashSet[string]]::new()
    foreach ($opener in $macroOpeners) {
        if ($opener -match '^(?<stem>.+)_BEGIN$') { [void]$macroClosers.Add($Matches['stem'] + '_END') }
    }

    $violations = @()

    foreach ($dir in $searchDirs) {
        if (-not (Test-Path $dir)) { continue }
        Get-ChildItem -Path $dir -Recurse -Include $fileTypes | ForEach-Object {
            $file = $_.FullName
            foreach ($ex in $excludePatterns) {
                if ($file -match $ex) { return }
            }

            $content = Get-Content $file -Raw
            if ($content -notmatch 'using\s+namespace\s+(?:::)?\s*std\s*;') { return }

            # Walk the file tracking block nesting: 'E' marks an `extern "C"` block, which does not
            # introduce a namespace, 'B' every other brace block (namespace, class, function, ...).
            $blocks       = [System.Collections.Generic.List[char]]::new()
            $macroNsDepth = 0
            $statement    = ''
            $state        = 'code'
            $lineNo       = 0

            foreach ($line in ($content -split '\r?\n')) {
                $lineNo++

                # The scope holding this line is the scope left open by the preceding lines.
                $inGlobal = $macroNsDepth -eq 0
                if ($inGlobal) {
                    foreach ($block in $blocks) {
                        if ($block -ne 'E') { $inGlobal = $false; break }
                    }
                }
                if ($inGlobal -and ($line -match $usingStdPattern)) {
                    $violations += "$file`:$lineNo"
                    Write-Host "[USING-STD] VIOLATION: $file`:$lineNo"
                }

                # Preprocessor lines never open or close a scope for the purposes of this check.
                if ($line -match '^\s*#') { continue }

                if ($state -eq 'code') {
                    if ($line -match '^\s*(?<name>[A-Za-z_][A-Za-z0-9_]*)\s*$') {
                        $macro = $Matches['name']
                        if ($macroOpeners.Contains($macro)) {
                            $macroNsDepth++
                        } elseif ($macroClosers.Contains($macro)) {
                            if ($macroNsDepth -gt 0) { $macroNsDepth-- }
                        }
                    }
                }

                for ($i = 0; $i -lt $line.Length; $i++) {
                    $c = $line[$i]
                    if ($state -eq 'line') { break }
                    if ($state -eq 'block') {
                        if ($c -eq '*' -and ($i + 1) -lt $line.Length -and $line[$i + 1] -eq '/') { $state = 'code'; $i++ }
                        continue
                    }
                    if ($state -eq 'str' -or $state -eq 'chr') {
                        if ($c -eq '\') { $i++; continue }
                        if (($state -eq 'str' -and $c -eq '"') -or ($state -eq 'chr' -and $c -eq "'")) { $state = 'code' }
                        continue
                    }
                    if ($c -eq '/' -and ($i + 1) -lt $line.Length -and $line[$i + 1] -eq '/') { $state = 'line'; break }
                    if ($c -eq '/' -and ($i + 1) -lt $line.Length -and $line[$i + 1] -eq '*') { $state = 'block'; $i++; continue }
                    if ($c -eq '"') { $state = 'str'; continue }
                    if ($c -eq "'") { $state = 'chr'; continue }

                    if ($c -eq '{') {
                        if ($statement -match '\bextern\b') { $blocks.Add('E') } else { $blocks.Add('B') }
                        $statement = ''
                    } elseif ($c -eq '}') {
                        if ($blocks.Count -gt 0) { $blocks.RemoveAt($blocks.Count - 1) }
                        $statement = ''
                    } elseif ($c -eq ';') {
                        $statement = ''
                    } else {
                        $statement += $c
                    }
                }

                if ($state -eq 'line') { $state = 'code' }
                if ($state -eq 'code') { $statement += ' ' }
            }
        }
    }

    return $violations
}

# ============================================================
# Main
# ============================================================
$cstdViolations     = Check-CStdHeaders
$bomViolations      = Check-BOM
$usingStdViolations = Check-GlobalUsingStd
$totalCount         = $cstdViolations.Count + $bomViolations.Count + $usingStdViolations.Count

if ($totalCount -gt 0) {
    Write-Host ""
    Write-Host "=============================="
    Write-Host "Found $totalCount violation(s):"
    Write-Host "  C++ wrapper C headers: $($cstdViolations.Count)"
    Write-Host "  UTF-8 BOM:             $($bomViolations.Count)"
    Write-Host "  global using std:      $($usingStdViolations.Count)"
    Write-Host "=============================="
    throw "CI FAILURE: $totalCount source violation(s) found."
} else {
    Write-Host "No violations found. All good."
}
