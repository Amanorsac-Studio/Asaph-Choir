# run_pluginval.ps1 — validate the VST3 at strictness 10 (Phase 4 step 4).
# Downloads pluginval if missing, then validates the built plugin.
param(
    [string]$PluginPath = "build-plugin\plugin\AsaphChoir_artefacts\Release\VST3\Asaph Choir.vst3",
    [int]$Strictness = 10
)

$ErrorActionPreference = "Stop"
$pluginval = Join-Path $PSScriptRoot "pluginval.exe"

if (-not (Test-Path $pluginval)) {
    Write-Host "Downloading pluginval..."
    $zip = Join-Path $env:TEMP "pluginval.zip"
    Invoke-WebRequest -Uri "https://github.com/Tracktion/pluginval/releases/latest/download/pluginval_Windows.zip" -OutFile $zip
    Expand-Archive $zip -DestinationPath $PSScriptRoot -Force
}

if (-not (Test-Path $PluginPath)) {
    throw "Plugin not found at $PluginPath — build with -DASAPH_BUILD_PLUGIN=ON first."
}

& $pluginval --strictness-level $Strictness --validate-in-process --output-dir "$PSScriptRoot\pluginval-logs" $PluginPath
if ($LASTEXITCODE -ne 0) { throw "pluginval failed (strictness $Strictness)" }
Write-Host "pluginval passed at strictness $Strictness"
