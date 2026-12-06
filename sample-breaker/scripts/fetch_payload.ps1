# Downloads everything the installer ships besides the plugin itself:
#   payload/models   - MDX-Net separation models (UVR public model repo)
#   payload/runtime  - ONNX Runtime with DirectML (GPU) + DirectML.dll
param(
    [string]$Out = "payload",
    [string]$OrtVersion = "1.22.0",
    [string]$DirectMLVersion = "1.15.4"
)

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"

function Get-File($url, $dest) {
    for ($i = 1; $i -le 4; $i++) {
        try {
            Write-Host "Descargando $url"
            Invoke-WebRequest -Uri $url -OutFile $dest -UseBasicParsing
            if ((Get-Item $dest).Length -gt 1000) { return }
        } catch { Write-Host "  intento $i fallido: $_" }
        Start-Sleep -Seconds (5 * $i)
    }
    throw "No se pudo descargar $url"
}

New-Item -ItemType Directory -Force -Path "$Out/models", "$Out/runtime", "tmp" | Out-Null

# --- Models -----------------------------------------------------------------
$base = "https://github.com/TRvlvr/model_repo/releases/download/all_public_uvr_models"
$models = @(
    "Kim_Vocal_2.onnx",
    "UVR-MDX-NET-Voc_FT.onnx",
    "UVR-MDX-NET-Inst_HQ_3.onnx",
    "kuielab_a_drums.onnx",
    "kuielab_a_bass.onnx"
)
foreach ($m in $models) {
    $dest = "$Out/models/$m"
    if (-not (Test-Path $dest)) { Get-File "$base/$m" $dest }
}

# --- ONNX Runtime (DirectML build) -----------------------------------------
Get-File "https://www.nuget.org/api/v2/package/Microsoft.ML.OnnxRuntime.DirectML/$OrtVersion" "tmp/ort.zip"
Expand-Archive -Force "tmp/ort.zip" "tmp/ort"
Copy-Item "tmp/ort/runtimes/win-x64/native/onnxruntime.dll" "$Out/runtime/sb_onnxruntime.dll"
Copy-Item "tmp/ort/LICENSE*" "$Out/runtime/" -ErrorAction SilentlyContinue

Get-File "https://www.nuget.org/api/v2/package/Microsoft.AI.DirectML/$DirectMLVersion" "tmp/dml.zip"
Expand-Archive -Force "tmp/dml.zip" "tmp/dml"
Copy-Item "tmp/dml/bin/x64-win/DirectML.dll" "$Out/runtime/DirectML.dll"

Get-ChildItem -Recurse $Out | Select-Object FullName, Length | Format-Table -AutoSize
