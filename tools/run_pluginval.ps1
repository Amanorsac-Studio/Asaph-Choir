# Validates the built Windows VST3 at the strictest level.
#   ./tools/run_pluginval.ps1 [path to .vst3]
param([string]$Plugin = "build-plugin/plugin/AsaphChoir_artefacts/Release/VST3/Asaph Choir.vst3")
$ErrorActionPreference = "Stop"
$dir = Join-Path ([IO.Path]::GetTempPath()) "pluginval-1.0.4"
$exe = Join-Path $dir "pluginval.exe"
if (-not (Test-Path $exe)) {
    New-Item -ItemType Directory -Force $dir | Out-Null
    Invoke-WebRequest "https://github.com/Tracktion/pluginval/releases/download/v1.0.4/pluginval_Windows.zip" -OutFile "$dir/pv.zip"
    Expand-Archive "$dir/pv.zip" $dir -Force
}
$full = (Resolve-Path $Plugin).Path
$p = Start-Process $exe -ArgumentList "--strictness-level 10 --validate-in-process --timeout-ms 180000 --validate `"$full`"" -Wait -PassThru -NoNewWindow
if ($p.ExitCode -ne 0) { throw "pluginval failed with exit code $($p.ExitCode)" }
Write-Host "pluginval passed at strictness 10"
