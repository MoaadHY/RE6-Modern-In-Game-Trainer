# Builds build\full (the trainer and the stand-alone character switch) and build\ro (diagnostics only). Needs Visual Studio with C++ x86 tools and CMake.
param([string[]]$Only = @('ro','full'))
$cmake = (Get-Command cmake -ErrorAction SilentlyContinue).Source
if (-not $cmake) {
  $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
  if (Test-Path $vswhere) { $cmake = & $vswhere -latest -products * -find '**\CMake\bin\cmake.exe' | Select-Object -First 1 }
}
if (-not $cmake) { Write-Error 'CMake was not found.'; exit 1 }
foreach ($b in $Only) {
  $ro = if ($b -eq 'ro') { 'ON' } else { 'OFF' }
  & $cmake -S $PSScriptRoot -B "$PSScriptRoot\build\$b" -A Win32 "-DREADONLY_BUILD=$ro" | Select-Object -Last 2
  & $cmake --build "$PSScriptRoot\build\$b" --config Release -- /v:m /nologo
  if ($LASTEXITCODE) { exit 1 }
}
