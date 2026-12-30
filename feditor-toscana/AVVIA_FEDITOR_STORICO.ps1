# Launcher for the compiled Historical Edition; API token is process-local.
$ErrorActionPreference = 'Stop'
$exe = Join-Path $PSScriptRoot 'omsi_f4_viewer.exe'
if (!(Test-Path -LiteralPath $exe)) { throw 'Eseguibile non presente. Eseguire prima COMPILA_STORICO.bat.' }
$old = $env:OHSOME_API_KEY
try {
    if (!$env:OHSOME_API_KEY) {
        Write-Host 'Per 2007-2011 occorre una chiave ohsome v2. Invio per usare solo il periodo dal 2012.'
        $secret = Read-Host 'Chiave API ohsome (facoltativa)' -AsSecureString
        if ($secret.Length -gt 0) {
            $ptr = [Runtime.InteropServices.Marshal]::SecureStringToBSTR($secret)
            try { $env:OHSOME_API_KEY = [Runtime.InteropServices.Marshal]::PtrToStringBSTR($ptr) }
            finally { [Runtime.InteropServices.Marshal]::ZeroFreeBSTR($ptr) }
        }
        $secret.Dispose()
    }
    Start-Process -FilePath $exe -WorkingDirectory $PSScriptRoot
} finally {
    $env:OHSOME_API_KEY = $old
}
