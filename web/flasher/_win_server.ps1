# zOnhand OS 1-Click Local Loopback Server for Windows (Zero Python / Zero Node / Zero Admin)
$ErrorActionPreference = "Stop"

try {
    [Console]::OutputEncoding = [System.Text.Encoding]::UTF8
} catch {}

$RootDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$RootFull = [System.IO.Path]::GetFullPath($RootDir)
if (-not $RootFull.EndsWith([System.IO.Path]::DirectorySeparatorChar)) {
    $RootPrefix = $RootFull + [System.IO.Path]::DirectorySeparatorChar
} else {
    $RootPrefix = $RootFull
}

function Open-FlasherBrowser {
    param([Parameter(Mandatory = $true)][string]$Url)

    $candidates = @(
        (Join-Path $env:LOCALAPPDATA "BraveSoftware\Brave-Browser\Application\brave.exe"),
        (Join-Path $env:ProgramFiles "BraveSoftware\Brave-Browser\Application\brave.exe"),
        (Join-Path ${env:ProgramFiles(x86)} "BraveSoftware\Brave-Browser\Application\brave.exe"),
        (Join-Path $env:LOCALAPPDATA "Google\Chrome\Application\chrome.exe"),
        (Join-Path $env:ProgramFiles "Google\Chrome\Application\chrome.exe"),
        (Join-Path ${env:ProgramFiles(x86)} "Google\Chrome\Application\chrome.exe"),
        (Join-Path $env:ProgramFiles "Microsoft\Edge\Application\msedge.exe"),
        (Join-Path ${env:ProgramFiles(x86)} "Microsoft\Edge\Application\msedge.exe")
    )

    foreach ($exe in $candidates) {
        if ($exe -and (Test-Path -LiteralPath $exe)) {
            Start-Process -FilePath $exe -ArgumentList $Url | Out-Null
            return (Split-Path -Leaf $exe)
        }
    }

    Start-Process -FilePath $Url | Out-Null
    return "default-browser"
}

function Test-ZonhandServerAlive {
    param([int]$Port)
    try {
        $req = [System.Net.WebRequest]::Create("http://127.0.0.1:$Port/manifest.json")
        $req.Timeout = 450
        $resp = $req.GetResponse()
        try {
            $sr = New-Object System.IO.StreamReader($resp.GetResponseStream(), [System.Text.Encoding]::UTF8)
            $body = $sr.ReadToEnd()
            return ($body -match "zOnhand OS")
        } finally {
            $resp.Close()
        }
    } catch {
        return $false
    }
}

function Get-MimeType {
    param([string]$Extension)
    switch ($Extension.ToLowerInvariant()) {
        ".html" { return "text/html; charset=utf-8" }
        ".js"   { return "application/javascript; charset=utf-8" }
        ".mjs"  { return "application/javascript; charset=utf-8" }
        ".css"  { return "text/css; charset=utf-8" }
        ".json" { return "application/json; charset=utf-8" }
        ".bin"  { return "application/octet-stream" }
        ".svg"  { return "image/svg+xml" }
        ".png"  { return "image/png" }
        ".txt"  { return "text/plain; charset=utf-8" }
        ".ico"  { return "image/x-icon" }
        default { return "application/octet-stream" }
    }
}

function Send-SimpleResponse {
    param(
        [System.Net.Sockets.NetworkStream]$Stream,
        [int]$StatusCode,
        [string]$Reason,
        [string]$BodyText,
        [bool]$SendBody
    )
    $bodyBytes = [System.Text.Encoding]::UTF8.GetBytes($BodyText)
    $headerText = "HTTP/1.1 $StatusCode $Reason`r`n" +
                  "Content-Type: text/plain; charset=utf-8`r`n" +
                  "Content-Length: $($bodyBytes.Length)`r`n" +
                  "Cache-Control: no-store`r`n" +
                  "Connection: close`r`n`r`n"
    $headerBytes = [System.Text.Encoding]::ASCII.GetBytes($headerText)
    $Stream.Write($headerBytes, 0, $headerBytes.Length)
    if ($SendBody -and $bodyBytes.Length -gt 0) {
        $Stream.Write($bodyBytes, 0, $bodyBytes.Length)
    }
    $Stream.Flush()
}

if (Test-ZonhandServerAlive -Port 8765) {
    $reuseUrl = "http://127.0.0.1:8765/"
    Write-Host "[OK] Trinh nap zOnhand dang chay san tai $reuseUrl"
    $opened = Open-FlasherBrowser -Url $reuseUrl
    Write-Host "[OK] Da mo trinh duyet ($opened)."
    exit 0
}

$listener = $null
$boundPort = 0
foreach ($candidatePort in 8765..8775) {
    $tryListener = $null
    try {
        $tryListener = New-Object System.Net.Sockets.TcpListener([System.Net.IPAddress]::Loopback, $candidatePort)
        $tryListener.Start(32)
        $listener = $tryListener
        $boundPort = $candidatePort
        break
    } catch {
        if ($tryListener -ne $null) {
            try { $tryListener.Stop() } catch {}
        }
    }
}

if ($null -eq $listener -or $boundPort -eq 0) {
    Write-Error "Khong mo duoc cong cuc bo 8765..8775 tren 127.0.0.1."
    exit 1
}

$flasherUrl = "http://127.0.0.1:$boundPort/"
Write-Host "================================================================"
Write-Host "  zOnhand OS - 1-Click USB Flasher Server (Metalio 4.7 Plus)"
Write-Host "================================================================"
Write-Host "  Dia chi: $flasherUrl"
Write-Host "  Thu muc: $RootFull"
Write-Host ""
Write-Host "  1. Tren Metalio (dpReader 1.8.9): Cai dat -> Nap ROM (BOOT)"
Write-Host "     (hoac giu AI + Nguon 3-5 giay roi nha ra)."
Write-Host "  2. Tren trinh duyet vua mo: bam 'Cai Dat zOnhand OS Tu Dong (1-Click)'"
Write-Host "     -> chon cong 'USB JTAG/serial debug unit (COM5)'."
Write-Host "  3. GIU NGUYEN CUA SO NAY trong luc nap. Dong cua so sau khi nap xong."
Write-Host "================================================================"

$browserUsed = Open-FlasherBrowser -Url $flasherUrl
Write-Host "[*] Da mo trinh duyet ($browserUsed) tai $flasherUrl"

try {
    while ($true) {
        $client = $listener.AcceptTcpClient()
        try {
            $client.ReceiveTimeout = 3000
            $client.SendTimeout = 20000
            $stream = $client.GetStream()
            $reader = New-Object System.IO.StreamReader($stream, [System.Text.Encoding]::ASCII, $false, 4096, $true)
            $requestLine = $reader.ReadLine()
            if ([string]::IsNullOrWhiteSpace($requestLine)) {
                continue
            }

            while ($true) {
                $hdrLine = $reader.ReadLine()
                if ($null -eq $hdrLine -or $hdrLine.Length -eq 0) {
                    break
                }
            }

            $parts = $requestLine.Split(' ')
            if ($parts.Length -lt 2) {
                Send-SimpleResponse -Stream $stream -StatusCode 400 -Reason "Bad Request" -BodyText "Bad Request" -SendBody $true
                continue
            }

            $method = $parts[0].ToUpperInvariant()
            if ($method -ne "GET" -and $method -ne "HEAD") {
                Send-SimpleResponse -Stream $stream -StatusCode 405 -Reason "Method Not Allowed" -BodyText "Method Not Allowed" -SendBody $true
                continue
            }
            $isHead = ($method -eq "HEAD")

            $rawTarget = $parts[1]
            $qIdx = $rawTarget.IndexOf('?')
            if ($qIdx -ge 0) { $rawTarget = $rawTarget.Substring(0, $qIdx) }
            $hIdx = $rawTarget.IndexOf('#')
            if ($hIdx -ge 0) { $rawTarget = $rawTarget.Substring(0, $hIdx) }

            $decoded = [Uri]::UnescapeDataString($rawTarget)
            if ($decoded -eq "/" -or [string]::IsNullOrEmpty($decoded)) {
                $decoded = "/index.html"
            }

            $rel = $decoded.TrimStart('/').Replace('/', [System.IO.Path]::DirectorySeparatorChar)
            if ([string]::IsNullOrEmpty($rel)) {
                $rel = "index.html"
            }

            if ($rel.Contains("..") -or $rel.Contains(":")) {
                Send-SimpleResponse -Stream $stream -StatusCode 403 -Reason "Forbidden" -BodyText "Forbidden" -SendBody (-not $isHead)
                continue
            }

            $candidatePath = [System.IO.Path]::GetFullPath((Join-Path $RootFull $rel))
            if (-not $candidatePath.StartsWith($RootPrefix, [System.StringComparison]::OrdinalIgnoreCase)) {
                Send-SimpleResponse -Stream $stream -StatusCode 403 -Reason "Forbidden" -BodyText "Forbidden" -SendBody (-not $isHead)
                continue
            }

            if (Test-Path -LiteralPath $candidatePath -PathType Container) {
                $candidatePath = [System.IO.Path]::GetFullPath((Join-Path $candidatePath "index.html"))
                if (-not $candidatePath.StartsWith($RootPrefix, [System.StringComparison]::OrdinalIgnoreCase)) {
                    Send-SimpleResponse -Stream $stream -StatusCode 403 -Reason "Forbidden" -BodyText "Forbidden" -SendBody (-not $isHead)
                    continue
                }
            }

            if (-not (Test-Path -LiteralPath $candidatePath -PathType Leaf)) {
                Send-SimpleResponse -Stream $stream -StatusCode 404 -Reason "Not Found" -BodyText "Not Found" -SendBody (-not $isHead)
                continue
            }

            $fileBytes = [System.IO.File]::ReadAllBytes($candidatePath)
            $mime = Get-MimeType -Extension ([System.IO.Path]::GetExtension($candidatePath))
            $headers = "HTTP/1.1 200 OK`r`n" +
                       "Content-Type: $mime`r`n" +
                       "Content-Length: $($fileBytes.Length)`r`n" +
                       "Cache-Control: no-store`r`n" +
                       "Connection: close`r`n`r`n"
            $headerBytes = [System.Text.Encoding]::ASCII.GetBytes($headers)
            $stream.Write($headerBytes, 0, $headerBytes.Length)
            if (-not $isHead -and $fileBytes.Length -gt 0) {
                $stream.Write($fileBytes, 0, $fileBytes.Length)
            }
            $stream.Flush()
        } catch {
            # Ignore per-connection socket aborts from browser prefetch/cancel.
        } finally {
            try { $client.Close() } catch {}
        }
    }
} finally {
    try { $listener.Stop() } catch {}
}
