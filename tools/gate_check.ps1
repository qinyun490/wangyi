# 规范闸门检查脚本（§1.5 硬闸门）
# 用法: powershell -ExecutionPolicy Bypass -File tools/gate_check.ps1 [-Strict]
# 返回: exit 0 表示全部通过，exit 1 表示有 FAIL 项
#
# 说明:
#   -Strict   把全部 WARN 升级为 FAIL（收口前用）。欠账清单里的项同样会被升级——
#             即"欠账不许再拖"。
#   闸门1 红线支持 index.json 的 redlines[].scope：仓库相对路径通配符（正斜杠），
#             限定该条红线只扫哪些文件；不填 = 全 project/Source。
#   注意：本脚本自身必须保存为「UTF-8 带 BOM」，否则 PowerShell 5.1 会按 ANSI 读，
#       中文关键词变乱码、闸门3a 全线误报（见 logs/dev/2026-11-06-视角反转修复.md 雷区3）。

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
    if ($script:Strict) {
        # --strict：WARN 一律升级为 FAIL（欠账清单也一起升级，欠账只许减不许增）
        Write-Fail "[--strict 升级] $msg"
        return
    }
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
            $content = Get-Content -Path $f.FullName -Raw -Encoding UTF8 -ErrorAction SilentlyContinue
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
    # 必须显式指定 UTF8：源码是无 BOM 的 UTF-8，PowerShell 5.1 默认按 ANSI 读会把中文关键词读成乱码
    $content = Get-Content -Path $filePath -TotalCount 30 -Encoding UTF8 -ErrorAction SilentlyContinue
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

$index = Get-Content -Path $script:IndexPath -Raw -Encoding UTF8 | ConvertFrom-Json
Write-Host "=== 规范闸门检查 ==="
Write-Host "仓库根: $script:RepoRoot"
Write-Host ("模式  : " + $(if ($Strict) { "--strict（WARN 升级为 FAIL）" } else { "普通（WARN 只提示）" }))
Write-Host ""

# ============================================================
# 闸门 1: 红线 grep（依赖方向 / 全局状态唯一出口 / 持久化唯一出口 / 禁止裸调参）
# ============================================================
Write-Host "闸门 1: 红线 grep"
$sourcePath = Join-Path $script:RepoRoot "project/Source"
$redlines = @($index.redlines)
if ($redlines.Count -eq 0) {
    # 空 redlines 会让本节"零输出地空转"——这是必须明确报出来的问题，不能装作通过
    Write-Warn "红线清单为空（index.json 的 redlines 是空数组）：§1.5 要求的红线检查实际没有在跑"
} else {
    Write-Host ("  已登记红线: " + $redlines.Count + " 条")
}
foreach ($rl in $redlines) {
    $pattern = $rl.pattern
    $description = $rl.name + " — " + $rl.description
    $whitelist = @()
    if ($rl.whitelist) { $whitelist = @($rl.whitelist) }
    # scope：限定本红线只扫哪些文件（仓库相对路径通配符，正斜杠）。不填 = 全 project/Source
    $scope = @()
    if ($rl.scope) { $scope = @($rl.scope) }

    $matchedAny = $false
    $items = Get-ChildItem -Path $sourcePath -Recurse -File -Include *.h,*.cpp -ErrorAction SilentlyContinue
    foreach ($f in $items) {
        $relPath = $f.FullName.Substring($script:RepoRoot.Length + 1)
        $relPathNorm = $relPath -replace "\\", "/"

        if ($scope.Count -gt 0) {
            $inScope = $false
            foreach ($sc in $scope) { if ($relPathNorm -like $sc) { $inScope = $true; break } }
            if (-not $inScope) { continue }
        }

        $inWhitelist = $false
        foreach ($wl in $whitelist) {
            if ($relPathNorm -like ($wl -replace "\\", "/")) { $inWhitelist = $true; break }
        }
        if ($inWhitelist) { continue }

        try {
            $content = Get-Content -Path $f.FullName -Raw -Encoding UTF8 -ErrorAction SilentlyContinue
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
    # 必须显式 -Encoding UTF8：无 BOM 的 UTF-8 源码在 PS 5.1 下按 ANSI 读会低估行数（曾漏报超行）
    $lines = (Get-Content -Path $f.FullName -Encoding UTF8).Count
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
    $content = Get-Content -Path $f.FullName -Raw -Encoding UTF8 -ErrorAction SilentlyContinue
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
$mapFiles = @(Get-ChildItem -Path $script:RepoRoot/project/Content -Recurse -File -Include *.umap -ErrorAction SilentlyContinue)
Write-Host "  发现地图文件: $($mapFiles.Count) 个"

# 汇总 Config 文本与 docs 文本，供 4a/4b/4c 用
$configText = ""
$configDir = Join-Path $script:RepoRoot "project/Config"
if (Test-Path $configDir) {
    foreach ($cf in (Get-ChildItem -Path $configDir -File -ErrorAction SilentlyContinue)) {
        $configText += (Get-Content -Path $cf.FullName -Raw -Encoding UTF8 -ErrorAction SilentlyContinue)
    }
}
$docsText = ""
foreach ($df in (Get-ChildItem -Path (Join-Path $script:RepoRoot "docs") -Recurse -File -Include *.md -ErrorAction SilentlyContinue)) {
    $docsText += (Get-Content -Path $df.FullName -Raw -Encoding UTF8 -ErrorAction SilentlyContinue)
}

# 4a: Config 里指向的地图必须真实存在（防"配置指着一个不存在的地图"）
$mapRefFail = 0
foreach ($key in @("GameDefaultMap", "EditorStartupMap", "ServerDefaultMap", "TransitionMap", "GameDefaultMapOverride")) {
    foreach ($m in [regex]::Matches($configText, ($key + "=(/Game/[^\r\n]+)"))) {
        $assetPath = $m.Groups[1].Value.Trim()
        $rel = ($assetPath -replace "^/Game/", "project/Content/") + ".umap"
        if (-not (Test-Path (Join-Path $script:RepoRoot $rel))) {
            Write-Fail "配置 $key 指向的地图不存在: $assetPath"
            $mapRefFail++
        }
    }
}
if ($mapRefFail -eq 0) {
    Write-Pass "  4a: Config 指向的地图全部存在"
}

# 4b: 默认 GameMode 指向的类必须在源码里存在
$gmFail = 0
foreach ($m in [regex]::Matches($configText, "GlobalDefaultGameMode=/Script/[A-Za-z0-9_]+\.([A-Za-z0-9_]+)")) {
    $cls = $m.Groups[1].Value
    if (-not (Test-SymbolExists -symbol $cls -searchPath (Join-Path $script:RepoRoot "project/Source"))) {
        Write-Fail "GlobalDefaultGameMode 指向的类在源码里不存在: $cls"
        $gmFail++
    }
}
if ($gmFail -eq 0) {
    Write-Pass "  4b: 默认 GameMode 类在源码里存在"
}

# 4c: 盘上的地图必须被 Config 或 docs 引用（防新增地图没人登记）
$unrefMap = @()
foreach ($mf in $mapFiles) {
    $baseName = $mf.BaseName
    if (($configText -match [regex]::Escape($baseName)) -or ($docsText -match [regex]::Escape($baseName))) {
        Write-Pass "  地图: $($mf.FullName.Substring($script:RepoRoot.Length + 1))"
    } else {
        $unrefMap += $mf.FullName.Substring($script:RepoRoot.Length + 1)
    }
}
foreach ($u in $unrefMap) {
    Write-Warn "地图未被任何 Config/docs 引用（疑似未登记）: $u"
}

Write-Warn "场景·预制体挂载审查：.umap/.uasset 为二进制格式，'每个场景只挂与本文件相关的节点与脚本' 仍需在编辑器中人工审查"

# ============================================================
# 闸门 5: 数据↔代码关联（§6.5 双向）
# ============================================================
Write-Host ""
Write-Host "闸门 5: 数据↔代码关联检查"

# 5a: 物品键双向对照 —— 表里配了的键必须有人读；代码读了的键必须在表里
#     本项目当前没有 DT_ 资产，唯一的"表"是代码里的默认物品表 + 07 文档里的物品表，故以二者对照
$codeItems = @()
$builderPath = Join-Path $script:RepoRoot "project/Source/wangyi/Private/Data/DefaultDataTableBuilder.cpp"
if (Test-Path $builderPath) {
    $builderText = Get-Content -Path $builderPath -Raw -Encoding UTF8
    foreach ($m in [regex]::Matches($builderText, 'AddDefault\(\s*TEXT\("([^"]+)"\)')) {
        $codeItems += $m.Groups[1].Value
    }
}
$docItems = @()
$itemsDocPath = Join-Path $script:RepoRoot "docs/Agent/07_编辑器接线清单.md"
if (Test-Path $itemsDocPath) {
    $itemsDocText = Get-Content -Path $itemsDocPath -Raw -Encoding UTF8
    foreach ($m in [regex]::Matches($itemsDocText, '(?m)^\|\s*([A-Za-z][A-Za-z0-9_]*)\s*\|\s*\d+\s*\|')) {
        $docItems += $m.Groups[1].Value
    }
}
if ($codeItems.Count -eq 0 -or $docItems.Count -eq 0) {
    Write-Warn "物品键双向对照跳过：代码侧 $($codeItems.Count) 项 / 文档侧 $($docItems.Count) 项"
} else {
    $missingInCode = @($docItems | Where-Object { $codeItems -notcontains $_ })
    $missingInDoc = @($codeItems | Where-Object { $docItems -notcontains $_ })
    if ($missingInCode.Count -gt 0) {
        Write-Fail "  物品表里配了但代码没有读: $($missingInCode -join ', ')"
    }
    if ($missingInDoc.Count -gt 0) {
        Write-Fail "  代码读了但物品表里没有: $($missingInDoc -join ', ')"
    }
    if ($missingInCode.Count -eq 0 -and $missingInDoc.Count -eq 0) {
        Write-Pass "  物品键双向一致（代码 $($codeItems.Count) 项 = 文档 $($docItems.Count) 项）"
    }
}

# 5b: 数据表资产（将来建了 DT_ 资产要在这里登记）
$dataTableFiles = @(Get-ChildItem -Path $script:RepoRoot/project/Content -Recurse -File -Include *.uasset -ErrorAction SilentlyContinue | Where-Object { $_.Name -like "*DT_*" -or $_.Name -like "*DataTable*" })
Write-Host "  发现数据表资产: $($dataTableFiles.Count) 个"

# 5c: 数据结构体必须真的被代码引用（防"死配置"）
$structUsage = 0
foreach ($f in (Get-ChildItem -Path $script:RepoRoot/project/Source -Recurse -File -Include *.h,*.cpp -ErrorAction SilentlyContinue)) {
    $content = Get-Content -Path $f.FullName -Raw -Encoding UTF8 -ErrorAction SilentlyContinue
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

# 文档内部互引：被引用的 Agent 文档必须在磁盘上存在（防"指向不存在文档"）
$agentDocs = @(Get-ChildItem -Path (Join-Path $script:RepoRoot "docs") -Recurse -File -Include *.md -ErrorAction SilentlyContinue)
$brokenRef = 0
foreach ($df in $agentDocs) {
    $body = Get-Content -Path $df.FullName -Raw -Encoding UTF8 -ErrorAction SilentlyContinue
    foreach ($m in [regex]::Matches($body, '\b(\d{2}_[^\s\)\]，,、。]+\.md)')) {
        $refName = $m.Groups[1].Value
        $found = $agentDocs | Where-Object { $_.Name -eq $refName }
        if (-not $found) {
            # 普通模式只提示；--strict 会升级为 FAIL（收口时必须清零）
            Write-Warn "文档互引悬空: $($df.Name) 指向不存在的 $refName"
            $brokenRef++
        }
    }
}
if ($brokenRef -eq 0) {
    Write-Pass "  文档互引: 无悬空引用"
}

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
