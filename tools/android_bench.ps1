# Flies through a world on a phone over adb and prints the frame times. Nothing is saved.
# The phone must be unlocked with Falcon signed in. -Speed: blocks a second (6 a sprint, 22 creative flying, 0 standing still).
param([double]$Seconds = 40, [double]$Speed = 22, [string]$World = "New World", [string]$Adb = "adb", [int]$PlayX = 0, [int]$PlayY = 0)
$app = "xyz.literaluu.falcon"
$files = "/sdcard/Android/data/$app/files"
& $Adb shell am force-stop $app
& $Adb shell "mkdir -p $files && echo '$Seconds $Speed $World' > $files/bench.txt"
& $Adb logcat -c
& $Adb shell monkey -p $app -c android.intent.category.LAUNCHER 1 | Out-Null
Start-Sleep -Seconds 6
if ($PlayX -eq 0) {
    Write-Output "Press Play on the phone (or pass -PlayX -PlayY, where the button is)."
} else {
    & $Adb shell input tap $PlayX $PlayY
}
$limit = (Get-Date).AddSeconds($Seconds + 240)
while ((Get-Date) -lt $limit) {
    Start-Sleep -Seconds 5
    $log = & $Adb logcat -d -s "falcon:*"
    if ($log -match "worker time|no frames were measured|crash:") { break }
}
$log | Select-String "benchmark|frame time|CPU work|GPU time|headroom|RAM \(|LOD CPU|chunks,|mesh buffer|frames over|worker time|perf:|crash" | ForEach-Object { $_.Line -replace "^.*?falcon\s*:\s*", "" }
