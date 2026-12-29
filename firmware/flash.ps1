# Compila, flashea y abre el monitor serie del Desk Buddy.
# Uso (desde cualquier PowerShell):
#   powershell -ExecutionPolicy Bypass -File D:\DeskbuddyCompleto\firmware\flash.ps1 COM7
# Añade "borrar" para empezar de cero (WiFi, emparejamiento y tareas):
#   powershell -ExecutionPolicy Bypass -File D:\DeskbuddyCompleto\firmware\flash.ps1 COM7 borrar
# Salir del monitor: Ctrl+]
param(
    [Parameter(Mandatory = $true)][string]$Puerto,
    [string]$Modo = ""
)

$env:IDF_TOOLS_PATH = "D:\Espressif"
$env:IDF_PATH = "D:\Espressif\frameworks\esp-idf-v6.1.1"
. "$env:IDF_PATH\export.ps1" | Out-Null
Set-Location $PSScriptRoot

if ($Modo -eq "borrar") {
    idf.py -p $Puerto erase-flash flash monitor
} else {
    idf.py -p $Puerto flash monitor
}
