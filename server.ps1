param(
  [int]$Port = 8090,
  [string]$Root = $PSScriptRoot
)

$webRoot = Join-Path $Root "web"
$exePath = Join-Path $Root "cinc.exe"

$listener = New-Object System.Net.HttpListener
$prefix = "http://localhost:$Port/"
$listener.Prefixes.Add($prefix)
$listener.Start()
Write-Host "C-in-C IDE running at $prefix"

$mimeTypes = @{
  ".html" = "text/html; charset=utf-8"
  ".css"  = "text/css; charset=utf-8"
  ".js"   = "application/javascript; charset=utf-8"
  ".json" = "application/json; charset=utf-8"
}

try {
  while ($listener.IsListening) {
    $context = $listener.GetContext()
    $request = $context.Request
    $response = $context.Response

    if ($request.HttpMethod -eq "POST" -and $request.Url.AbsolutePath -eq "/api/compile") {
      $reader = New-Object System.IO.StreamReader($request.InputStream, [System.Text.Encoding]::UTF8)
      $body = $reader.ReadToEnd()
      $payload = $body | ConvertFrom-Json

      if (-not (Test-Path $exePath)) {
        $errJson = '{"error":"cinc.exe not found. Compile the C compiler first (see README.md)."}'
        $bytes = [System.Text.Encoding]::UTF8.GetBytes($errJson)
        $response.ContentType = "application/json; charset=utf-8"
        $response.StatusCode = 500
        $response.OutputStream.Write($bytes, 0, $bytes.Length)
        $response.Close()
        continue
      }

      $tmpFile = [System.IO.Path]::GetTempFileName()
      [System.IO.File]::WriteAllText($tmpFile, [string]$payload.code, (New-Object System.Text.UTF8Encoding($false)))

      $argsList = @($tmpFile, "--json")
      if ($payload.run -eq $true) { $argsList += "--run" }
      if ($payload.input) {
        $escapedInput = ([string]$payload.input) -replace '"', '\"'
        $argsList += "--input"
        $argsList += $escapedInput
      }

      $psi = New-Object System.Diagnostics.ProcessStartInfo
      $psi.FileName = $exePath
      $psi.Arguments = ($argsList | ForEach-Object { "`"$_`"" }) -join " "
      $psi.RedirectStandardOutput = $true
      $psi.RedirectStandardError = $true
      $psi.UseShellExecute = $false
      $psi.CreateNoWindow = $true

      $proc = [System.Diagnostics.Process]::Start($psi)
      $outText = $proc.StandardOutput.ReadToEnd()
      $proc.WaitForExit()
      Remove-Item $tmpFile -ErrorAction SilentlyContinue

      $bytes = [System.Text.Encoding]::UTF8.GetBytes($outText)
      $response.ContentType = "application/json; charset=utf-8"
      $response.ContentLength64 = $bytes.Length
      $response.OutputStream.Write($bytes, 0, $bytes.Length)
      $response.Close()
      continue
    }

    $relPath = $request.Url.AbsolutePath.TrimStart("/")
    if ([string]::IsNullOrWhiteSpace($relPath)) { $relPath = "index.html" }

    $safePath = Join-Path $webRoot ($relPath -replace "/", "\")
    $fullRoot = [System.IO.Path]::GetFullPath($webRoot)
    $fullTarget = [System.IO.Path]::GetFullPath($safePath)

    if (-not $fullTarget.StartsWith($fullRoot) -or -not (Test-Path $fullTarget -PathType Leaf)) {
      $response.StatusCode = 404
      $bytes = [System.Text.Encoding]::UTF8.GetBytes("404 Not Found")
      $response.OutputStream.Write($bytes, 0, $bytes.Length)
      $response.Close()
      continue
    }

    $ext = [System.IO.Path]::GetExtension($fullTarget).ToLowerInvariant()
    $response.ContentType = if ($mimeTypes.ContainsKey($ext)) { $mimeTypes[$ext] } else { "application/octet-stream" }
    $response.AddHeader("Cache-Control", "no-store, no-cache, must-revalidate")
    $bytes = [System.IO.File]::ReadAllBytes($fullTarget)
    $response.ContentLength64 = $bytes.Length
    $response.OutputStream.Write($bytes, 0, $bytes.Length)
    $response.Close()
  }
} finally {
  $listener.Stop()
}
