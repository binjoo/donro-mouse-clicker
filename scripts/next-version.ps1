# 计算下一个发布版本号：vYY.M.D.N
#   YY = 两位年份，M = 月，D = 日，N = 当天第几版（从 0 开始，按已有 tag 自动递增）
# 只输出一行版本号到 stdout，供 release.bat 读取。
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot

$today  = Get-Date -Format 'yy.M.d'
$prefix = "v$today."

$max = -1
$tags = & git -C $root tag -l "$prefix*" 2>$null
if ($LASTEXITCODE -ne 0) { throw "git tag failed (is this a git repository?)" }
foreach ($t in @($tags)) {
    if ($t -match '^v\d+\.\d+\.\d+\.(\d+)$') {
        $n = [int]$Matches[1]
        if ($n -gt $max) { $max = $n }
    }
}

Write-Output ("{0}{1}" -f $prefix, ($max + 1))
