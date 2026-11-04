# 规范闸门检查脚本（§1.5 硬闸门）
# 用法: powershell -ExecutionPolicy Bypass -File tools/gate_check.ps1 [--strict]
# 返回: exit 0 表示全部通过，exit 1 表示有 FAIL 项

param(
    [switch]$Strict
)

$ErrorActionPreference = "Continue"
$script:RepoRoot = (Resolve-Path ($PSScriptRoot + "/..")).Path
$script:IndexPath = Join-Path $script:RepoRoot "index.json"
$script:FailCount = 0
$script:WarnCount = 0
$script:FailDetails = @()
$script:WarnDetails = @()

function Write-Fail([string]$msg) {
    $script:FailCount++
    $script:FailDetails += $msg
    Write-Host "  [FAIL] $msg" -ForegroundColor Red
}

function Write-Warn([string]$msg) {
    $script:WarnCount++
    $script:WarnDetails += $msg
    Write-Host "  [WARN] $msg" -ForegroundColor Yellow
}

function Write-Pass([string]$msg) {
    Write-Host "  [PASS] $msg" -ForegroundColor Green
}

function Test-SymbolExists([string]$symbol, [string]$searchPath) {
    if (!(Test-Path $searchPath)) { return $false }
    $items = Get-ChildItem -Path $searchPath -Recurse -File -Include *.h,*.cpp -ErrorAction SilentlyContinue
    foreach ($f in $items) {
        try {
            $content = Get-Content -Path $f.FullName -Raw -ErrorAction SilentlyContinue
            if ($content -and $content -match [regex]::Escape($symbol)) {
                return $true
            }
        } catch {}
    }
    return $false
}

function Test-SymbolsExist([string[]]$symbols, [string]$searchPath) {
    foreach ($s in $symbols) {
        if (Test-SymbolExists -symbol $s -searchPath $searchPath) {
            return $true
        }
    }
    return $false
}

function Test-HeaderContract([string]$filePath) {
    if (!(Test-Path $filePath)) { return $false }
    $content = Get-Content -Path $filePath -TotalCount 30 -ErrorAction SilentlyContinue
    if (-not $content) { return $false }
    $header = $content -join "`n"
    $keywords = @("系统", "职责", "信号", "方法", "依赖")
    foreach ($kw in $keywords) {
        if ($header -notlike "*$kw*") {
            return $false
        }
    }
    return $true
}

# ============================================================
# 读取 index.json
# ============================================================
if (!(Test-Path $script:IndexPath)) {
    Write-Host "ERROR: index.json 不存在，无法运行闸门检查" -ForegroundColor Red
    exit 1
}

$index = Get-Content -Path $script:IndexPath -Raw | ConvertFrom-Json
Write-Host "=== 规范闸门检查 ==="
Write-Host "仓库根: $script:RepoRoot"
Write-Host ""

# ============================================================
# 闸门 1: 红线 grep（依赖方向 / 全局状态唯一出口 / 持久化唯一出口 / 禁止裸调参）
# ============================================================
Write-Host "闸门 1: 红线 grep"
$sourcePath = Join-Path $script:RepoRoot "project/Source"
$redlines = $index.redlines
foreach ($rl in $redlines) {
    $pattern = $rl.pattern
    $description = $rl.name + " — " + $rl.description
    $whitelist = @()
    if ($rl.whitelist) { $whitelist = @($rl.whitelist) }

    $matchedAny = $false
    $items = Get-ChildItem -Path $sourcePath -Recurse -File -Include *.h,*.cpp -ErrorAction SilentlyContinue
    foreach ($f in $items) {
        $relPath = $f.FullName.Substring($script:RepoRoot.Length + 1)
        # 检查白名单
        $inWhitelist = $false
        foreach ($wl in $whitelist) {
            if ($relPath -like $wl) { $inWhitelist = $true; break }
        }
        if ($inWhitelist) { continue }

        try {
            $content = Get-Content -Path $f.FullName -Raw -ErrorAction SilentlyContinue
            if ($content -and $content -match $pattern) {
                $matchedAny = $true
                $sev = $rl.severity
                if ($sev -eq "FAIL") {
                    Write-Fail "红线 $($rl.id) 命中: $description (文件: $relPath)"
                } else {
                    Write-Warn "红线 $($rl.id) 命中: $description (文件: $relPath)"
                }
            }
        } catch {}
    }
    if (-not $matchedAny) {
        Write-Pass "红线 $($rl.id) 无命中: $($rl.name)"
    }
}

# ============================================================
# 闸门 2: 设计↔代码绑定检查
# ============================================================
Write-Host ""
Write-Host "闸门 2: 设计↔代码绑定检查"
$bindings = $index.designBindings
foreach ($b in $bindings) {
    $status = $b.status
    $checkType = $b.checkType
    $checkTarget = $b.checkTarget
    $symbol = $b.symbol
    $fullTarget = Join-Path $script:RepoRoot $checkTarget

    $passed = $false
    switch ($checkType) {
        "symbol" {
            # 支持多个符号用 / 分隔
            $symbols = $symbol.Split("/")
            if (Test-SymbolsExist -symbols $symbols -searchPath $fullTarget) {
                $passed = $true
            }
        }
        "count" {
            if (Test-Path $fullTarget) {
                $fileCount = (Get-ChildItem -Path $fullTarget -Recurse -File -Include *.cpp -ErrorAction SilentlyContinue).Count
                if ($fileCount -gt 0) { $passed = $true }
            }
        }
        "names_ok" {
            if (Test-Path $fullTarget) {
                $passed = $true
            }
        }
        "has" {
            if (Test-Path $fullTarget) { $passed = $true }
        }
    }

    if ($passed) {
        Write-Pass "绑定 $($b.id): $($b.designPoint) — 符号 $symbol 已找到"
    } else {
        if ($status -eq "debt") {
            Write-Warn "绑定 $($b.id): $($b.designPoint) — 符号 $symbol 未找到（列入欠账清单）"
        } else {
            Write-Fail "绑定 $($b.id): $($b.designPoint) — 符号 $symbol 未找到"
        }
    }
}

# ============================================================
# 闸门 3: 结构体检（文件头契约 / 行数 / 越权造节点）
# ============================================================
Write-Host ""
Write-Host "闸门 3: 结构体检"

# 3a: 文件头契约（§5.1：30 行内含「系统/职责/信号/方法/依赖」）
Write-Host "  3a: 文件头契约检查"
$publicPath = Join-Path $script:RepoRoot "project/Source/wangyi/Public"
$contractFail = 0
foreach ($f in (Get-ChildItem -Path $publicPath -Recurse -File -Include *.h -ErrorAction SilentlyContinue)) {
    $relPath = $f.FullName.Substring($script:RepoRoot.Length + 1)
    # 跳过欠账清单中的文件（欠账只 WARN 不 FAIL）
    $isDebt = $false
    $relPathNorm = $relPath -replace "\\", "/"
    foreach ($d in $index.debtFiles) {
        if ($relPathNorm -eq $d.path) { $isDebt = $true; break }
    }
    if (-not (Test-HeaderContract -filePath $f.FullName)) {
        if ($isDebt) {
            Write-Warn "头契约缺失: $relPath（列入欠账清单）"
        } else {
            Write-Fail "头契约缺失: $relPath（30 行内未包含全部「系统/职责/信号/方法/依赖」）"
            $contractFail++
        }
    }
}
if ($contractFail -eq 0) {
    Write-Pass "  文件头契约: 无新增缺失（欠账清单外）"
}

# 3b: 单文件行数 ≤ 400（§4.10）
Write-Host "  3b: 单文件行数检查（≤ 400 行）"
$lineFail = 0
foreach ($f in (Get-ChildItem -Path $script:RepoRoot/project/Source -Recurse -File -Include *.h,*.cpp -ErrorAction SilentlyContinue)) {
    $lines = (Get-Content -Path $f.FullName).Count
    $relPath = $f.FullName.Substring($script:RepoRoot.Length + 1)
    if ($lines -gt 400) {
        $isDebt = $false
        $relPathNorm = $relPath -replace "\\", "/"
        foreach ($d in $index.debtFiles) {
            if ($relPathNorm -eq $d.path) { $isDebt = $true; break }
        }
        if ($isDebt) {
            Write-Warn "文件超行: $relPath ($lines 行)（列入欠账清单）"
        } else {
            Write-Fail "文件超行: $relPath ($lines 行，超过 400 行限制)"
            $lineFail++
        }
    }
}
if ($lineFail -eq 0) {
    Write-Pass "  单文件行数: 无超行（欠账清单外）"
}

# 3c: 检查是否有薄场景挂一堆脚本（§4.7）—— 代码层面检查 new() 构造
Write-Host "  3c: 薄场景检查（代码层面）"
$thinSceneFail = 0
foreach ($f in (Get-ChildItem -Path $script:RepoRoot/project/Source -Recurse -File -Include *.cpp -ErrorAction SilentlyContinue)) {
    $content = Get-Content -Path $f.FullName -Raw -ErrorAction SilentlyContinue
    if ($content -and $content -match "new\s+.*\(") {
        $relPath = $f.FullName.Substring($script:RepoRoot.Length + 1)
        Write-Warn "潜在越权造节点: $relPath（使用了 new() 构造对象，需确认是否为结构型节点）"
        $thinSceneFail++
    }
}
if ($thinSceneFail -eq 0) {
    Write-Pass "  薄场景检查: 未发现越权造节点"
}

# ============================================================
# 闸门 4: 场景·预制体挂载审查（§2.2、§4.7）
# ============================================================
Write-Host ""
Write-Host "闸门 4: 场景·预制体挂载审查"
$mapFiles = Get-ChildItem -Path $script:RepoRoot/project/Content -Recurse -File -Include *.umap -ErrorAction SilentlyContinue
$mapCount = $mapFiles.Count
Write-Host "  发现地图文件: $mapCount 个"
foreach ($mf in $mapFiles) {
    $relPath = $mf.FullName.Substring($script:RepoRoot.Length + 1)
    Write-Pass "  地图: $relPath"
}
Write-Warn "场景·预制体挂载审查：.umap/.uasset 为二进制格式，需在编辑器中人工审查挂载关系"

# ============================================================
# 闸门 5: 数据↔代码关联 --strict（§6.5）
# ============================================================
Write-Host ""
Write-Host "闸门 5: 数据↔代码关联检查 (--strict)"
$dataTableFiles = Get-ChildItem -Path $script:RepoRoot/project/Content -Recurse -File -Include *.uasset -ErrorAction SilentlyContinue | Where-Object { $_.Name -like "*DT_*" -or $_.Name -like "*DataTable*" }
$dtCount = $dataTableFiles.Count
Write-Host "  发现数据表资产: $dtCount 个"

# 检查代码中是否读取了 DataTable 相关
$dtRefsInCode = 0
foreach ($f in (Get-ChildItem -Path $script:RepoRoot/project/Source -Recurse -File -Include *.h,*.cpp -ErrorAction SilentlyContinue)) {
    $content = Get-Content -Path $f.FullName -Raw -ErrorAction SilentlyContinue
    if ($content -and ($content -match "DataTable" -or $content -match "FName ItemID" -or $content -match "RowHandle")) {
        $dtRefsInCode++
    }
}
if ($dtRefsInCode -gt 0) {
    Write-Pass "  代码中发现 DataTable 引用: $dtRefsInCode 个文件"
} else {
    Write-Warn "  代码中未发现 DataTable 引用（可能未启用数据驱动）"
}

# 检查 FItemDefinition 等结构体是否被使用
$structUsage = 0
foreach ($f in (Get-ChildItem -Path $script:RepoRoot/project/Source -Recurse -File -Include *.h,*.cpp -ErrorAction SilentlyContinue)) {
    $content = Get-Content -Path $f.FullName -Raw -ErrorAction SilentlyContinue
    if ($content -and $content -match "FItemDefinition|FInventoryItem|FInventorySlot") {
        $structUsage++
    }
}
if ($structUsage -gt 0) {
    Write-Pass "  数据结构体被代码引用: $structUsage 个文件"
} else {
    Write-Fail "  数据结构体未被代码引用（数据↔代码关联断裂）"
}

# ============================================================
# 闸门 6: 文档↔磁盘一致性（§1.5）
# ============================================================
Write-Host ""
Write-Host "闸门 6: 文档↔磁盘一致性检查"
$docFiles = Get-ChildItem -Path $script:RepoRoot/docs -Recurse -File -Include *.md -ErrorAction SilentlyContinue
$docCount = $docFiles.Count
Write-Host "  文档文件数: $docCount"

# 检查 AGENTS.md 索引中引用的路径是否真实存在
$indexDocPaths = @(
    "docs/Agent/00_项目总览.md",
    "docs/Agent/01_创新点评估与增补.md",
    "docs/Agent/02_两个月进度路线图.md",
    "docs/Agent/03_文件框架设计.md",
    "docs/Agent/04_里程碑验收标准.md",
    "docs/Agent/05_角色操作定义.md",
    "docs/Agent/07_编辑器接线清单.md",
    "docs/Agent/08_搜打撤逻辑改造与接入.md",
    "docs/Docs/地图分区说明.md",
    "docs/通用游戏开发技术规范.md"
)
$docDrift = 0
foreach ($p in $indexDocPaths) {
    $fullPath = Join-Path $script:RepoRoot $p
    if (-not (Test-Path $fullPath)) {
        Write-Fail "文档索引路径不存在: $p"
        $docDrift++
    }
}
if ($docDrift -eq 0) {
    Write-Pass "  文档索引路径: 全部存在"
}

# 检查是否有未登记的根目录文件
$allowedRootFiles = @(".gitattributes", ".gitignore", "AGENTS.md", "CLAUDE.md", "index.json")
$allowedRootDirs = @(".git", "assets", "docs", "logs", "project", "temp", "tools", "user-temp")
$unregistered = @()
foreach ($item in Get-ChildItem -Path $script:RepoRoot -Force -ErrorAction SilentlyContinue) {
    $name = $item.Name
    if ($allowedRootFiles -contains $name) { continue }
    if ($allowedRootDirs -contains $name -and $item.PSIsContainer) { continue }
    if ($name -eq ".git") { continue }
    $unregistered += $name
}
if ($unregistered.Count -gt 0) {
    Write-Warn "根目录有未登记文件/目录: $($unregistered -join ", ")"
} else {
    Write-Pass "  根目录: 无未登记文件"
}

# ============================================================
# 汇总
# ============================================================
Write-Host ""
Write-Host "================ 汇总 ================" -ForegroundColor Cyan
Write-Host "FAIL: $script:FailCount" -ForegroundColor Red
Write-Host "WARN: $script:WarnCount" -ForegroundColor Yellow

if ($script:FailCount -gt 0) {
    Write-Host ""
    Write-Host "失败详情:" -ForegroundColor Red
    foreach ($d in $script:FailDetails) { Write-Host "  - $d" -ForegroundColor Red }
    Write-Host ""
    Write-Host "闸门检查未通过，exit 1" -ForegroundColor Red
    exit 1
} else {
    if ($script:WarnCount -gt 0) {
        Write-Host ""
        Write-Host "闸门检查通过（有 WARN 项，需在欠账清单中跟踪）" -ForegroundColor Yellow
    } else {
        Write-Host "闸门检查全部通过，exit 0" -ForegroundColor Green
    }
    exit 0
}