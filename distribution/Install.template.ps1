# GeminiChan desktop bundle. This script never launches the program.
[CmdletBinding()]
param(
    [string]$DesktopDirectory = [Environment]::GetFolderPath('DesktopDirectory'),
    [switch]$Quiet
)
$ErrorActionPreference = 'Stop'
$pluginName = 'gemini-chan-theme'
$pluginDir = Join-Path $env:USERPROFILE ".gemini\config\plugins\$pluginName"
$programDir = Join-Path $env:LOCALAPPDATA 'GeminiChan'
$agy = Join-Path $env:LOCALAPPDATA 'Programs\Antigravity\Antigravity.exe'
$exe = Join-Path $programDir 'GeminiChan.exe'
$shortcut = Join-Path $DesktopDirectory 'GeminiChan - AGY.lnk'
$files = [ordered]@{
    'TEMPLATE' = $(throw 'Use Install.ps1 from the Windows release.')
}
function Get-GeminiChanChecksum([string]$FilePath) {
    $algorithm = [System.Security.Cryptography.SHA256]::Create()
    try {
        $stream = [IO.File]::OpenRead($FilePath)
        try { return [BitConverter]::ToString($algorithm.ComputeHash($stream)).Replace('-','') }
        finally { $stream.Dispose() }
    } finally { $algorithm.Dispose() }
}
function Install-GeminiChanBundle {
    if (![Environment]::Is64BitOperatingSystem) { throw '需要 64 位 Windows。' }
    if (!(Test-Path -LiteralPath $agy -PathType Leaf)) {
        throw '没有找到默认路径的 Antigravity 客户端。请参阅说明中的手动安装方法。'
    }
    if (!(Test-Path -LiteralPath $DesktopDirectory -PathType Container)) { throw '找不到桌面目录。' }
    foreach ($item in @($pluginDir,$programDir,$shortcut)) {
        if (Test-Path -LiteralPath $item) { throw "已有同名项目，安装已停止，不会覆盖原文件。$([Environment]::NewLine)$item" }
    }
    foreach ($rel in $files.Keys) {
        $src = Join-Path $PSScriptRoot $rel
        if (!(Test-Path -LiteralPath $src -PathType Leaf) -or
            (Get-GeminiChanChecksum $src) -ne $files[$rel]) {
            throw "压缩包不完整或文件已被改动。请重新完整解压。$rel"
        }
    }
    $shell = New-Object -ComObject WScript.Shell
    $link = $shell.CreateShortcut($shortcut)
    $link.TargetPath = $exe
    $link.Arguments = '--launch'
    $link.WorkingDirectory = $programDir
    $link.IconLocation = "$agy,0"
    $link.Description = '打开 Antigravity 和 Gemini 娘主题伴随程序'
    $null = [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($pluginDir))
    $null = New-Item -ItemType Directory -Path $pluginDir
    $null = New-Item -ItemType Directory -Path $programDir
    foreach ($rel in $files.Keys) {
        $src = Join-Path $PSScriptRoot $rel
        if ($rel -eq 'Windows\GeminiChan.exe') { $dest = $exe }
        else { $dest = Join-Path $pluginDir $rel.Substring($pluginName.Length + 1) }
        $null = [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($dest))
        [IO.File]::Copy($src,$dest,$false)
        if ((Get-GeminiChanChecksum $dest) -ne $files[$rel]) {
            throw "安装校验未通过。$rel"
        }
    }
    $link.Save()
    if (!(Test-Path -LiteralPath $shortcut -PathType Leaf)) {throw '桌面快捷方式创建失败，请参阅手动启动说明。'}
}
try {
    Install-GeminiChanBundle
    $message = "安装完成。请用桌面上的 GeminiChan - AGY 打开客户端。$([Environment]::NewLine)在「设置 → 外观」中选择「Gemini 娘 · 星愿盲盒」。"
    if ($Quiet) { Write-Output 'Installed'; exit 0 }
    Add-Type -AssemblyName System.Windows.Forms
    $null = [Windows.Forms.MessageBox]::Show($message,'GeminiChan')
} catch {
    if ($Quiet) { [Console]::Error.WriteLine($_.Exception.Message); exit 1 }
    Add-Type -AssemblyName System.Windows.Forms
    $null = [Windows.Forms.MessageBox]::Show($_.Exception.Message,'GeminiChan')
    exit 1
}
