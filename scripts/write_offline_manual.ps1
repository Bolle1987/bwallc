# Copyright (c) 2027 Bolle - https://github.com/Bolle1987
param (
	[string] $Source,
	[Parameter (Mandatory = $true)] [string] $Target
)

$ErrorActionPreference = 'Stop'

if (-not $Source) {
	$Source = $env:BWALLC_MANUAL_SOURCE
}

if (-not $Source) {
	$Source = Join-Path (Split-Path -Parent $PSScriptRoot) 'docs\manual\bwall-manual.html'
}

if (-not (Test-Path -LiteralPath $Source -PathType Leaf)) {
	throw "The manual source '$Source' was not found: pass -Source (or set BWALLC_MANUAL_SOURCE)."
}

$open = '<!-- web-only -->'
$close = '<!-- /web-only -->'

$bytes = [System.IO.File]::ReadAllBytes($Source)
$utf8 = New-Object System.Text.UTF8Encoding($false)
$offset = 0

if ($bytes.Length -ge 3 -and $bytes[0] -eq 0xEF -and $bytes[1] -eq 0xBB -and $bytes[2] -eq 0xBF) {
	$offset = 3
}

$text = $utf8.GetString($bytes, $offset, $bytes.Length - $offset)

$openCount = ([regex]::Matches($text, [regex]::Escape($open))).Count
$closeCount = ([regex]::Matches($text, [regex]::Escape($close))).Count

if ($openCount -ne $closeCount) {
	throw "$openCount '$open' but $closeCount '$close' in $Source"
}

$options = [System.Text.RegularExpressions.RegexOptions]::Multiline -bor [System.Text.RegularExpressions.RegexOptions]::Singleline
$result = [regex]::Replace($text, '^[ \t]*<!-- web-only -->.*?<!-- /web-only -->[ \t]*\r?\n', '', $options)

if ($result.Contains($open) -or $result.Contains($close)) {
	throw "a web-only marker in $Source is not on a line of its own or not paired"
}

if ($result -match '<img\b') {
	throw "an <img> outside a web-only block in $Source"
}

$bwallOpen = '<!-- bwall-only -->'
$bwallClose = '<!-- /bwall-only -->'
$bwallOpenCount = ([regex]::Matches($result, [regex]::Escape($bwallOpen))).Count
$bwallCloseCount = ([regex]::Matches($result, [regex]::Escape($bwallClose))).Count

if ($bwallOpenCount -ne $bwallCloseCount) {
	throw "$bwallOpenCount '$bwallOpen' but $bwallCloseCount '$bwallClose' in $Source"
}

$result = [regex]::Replace($result, '^[ \t]*<!-- bwall-only -->[ \t]*\r?\n.*?^[ \t]*<!-- /bwall-only -->[ \t]*\r?\n', '', $options)
$result = [regex]::Replace($result, '<!-- bwall-only -->.*?<!-- /bwall-only -->', '', $options)

if ($result.Contains($bwallOpen) -or $result.Contains($bwallClose)) {
	throw "a bwall-only marker in $Source is not paired"
}

$result = [regex]::Replace($result, '(<[a-z][a-z0-9]*\b[^>]*\bclass="classic-only")\s+hidden(?=[\s>])', '$1')

$result = [regex]::Replace($result, 'Bolle1987/bwall(?![-\w.]|/(?:issues|security)\b)', 'Bolle1987/bwallc')

$kept = '<script\b.*?</script>|<style\b.*?</style>|https?://[^\s"''<>]+|\b(?:id|href|class|for)="[^"]*"'
$name = '(?<![\w/.-])bwall(?![a-zA-Z0-9]|-signing-key)'
$parts = [regex]::Split($result, "($kept)", $options)
$builder = New-Object System.Text.StringBuilder

for ($i = 0; $i -lt $parts.Length; $i++) {
	# Split puts the kept parts (the captured separators) at the odd indices
	if ($i % 2 -eq 1) {
		[void]$builder.Append($parts[$i])
	}
	else {
		[void]$builder.Append([regex]::Replace($parts[$i], $name, 'bwallc'))
	}
}

$result = $builder.ToString()

$protected = '<!--.*?-->|<(script|style|code|pre|kbd)\b[^>]*>.*?</\1\s*>|<[^>]+>|https?://[^\s"''<>]+|"\.\.\."'
$result = [regex]::Replace($result, "$protected|(?<ellipsis>[ \t\p{Zs}]*(?:\u2026|(?<!\.)\.\.\.(?!\.)))", {
	param($match)

	if ($match.Groups['ellipsis'].Success) {
		return [string][char]0x2026
	}

	return $match.Value
}, $options)

$result = $result.Replace('bwallc-Handbuch', 'bwall-classic-Handbuch').Replace('bwallc manual', 'bwall classic manual')

foreach ($title in @(@("title: 'bwall manual'", "title: 'bwall classic manual'"), @("title: 'bwall-Handbuch'", "title: 'bwall-classic-Handbuch'"))) {
	if (-not $result.Contains($title[0])) {
		throw "the page script of $Source has no $($title[0]) any more"
	}

	$result = $result.Replace($title[0], $title[1])
}

$tmp = $Target + '.tmp'
[System.IO.File]::WriteAllBytes($tmp, $utf8.GetBytes($result))
Move-Item -LiteralPath $tmp -Destination $Target -Force
