# Drive PCSX2 without window focus, for reference screenshots (see docs/building.md). From IMOQ_Decomp's asset-research history.
# PINE (enable it in PCSX2's advanced settings; TCP 127.0.0.1, slot 28011) writes memory, and a small hook in
# ccPad::Read ORs a button mask from INJECT into the pad state each frame, so presses never depend on focus.
#   pcsx2.ps1 -Exe <pcsx2-qt.exe> -Iso <image> -Steps "boot; hook; press start; wait 3; shot C:\path\a.png; quit"
# Steps: boot, hook, wait <seconds>, press <button[+button]> [ms], hold <buttons>, release,
# until <button> <fx,fy> <r,g,b> [timeout] (press every 2 s until a window pixel matches), shot <png>,
# save <slot>, load <slot>, read <address>, pad (pad 0 state), quit. Buttons: start select up down left right cross circle square triangle l1 r1 l2 r2 l3 r3.
param([Parameter(Mandatory)][string]$Exe, [string]$Iso, [Parameter(Mandatory)][string]$Steps, [int]$Port = 28011)
$ErrorActionPreference = 'Stop'
$INJECT = 0x000FFF00; $CAVE = 0x000FFE00
$HOOK = 0x00103190; $ORIGINAL = 0x8E430064L    # lw $v1, 0x64($s2) in ccPad::Read, after p0 is in $s0
$BUTTONS = @{ select = 0x0100; l3 = 0x0200; r3 = 0x0400; start = 0x0800; up = 0x1000; right = 0x2000; down = 0x4000;
              left = 0x8000; l2 = 0x0001; r2 = 0x0002; l1 = 0x0004; r1 = 0x0008; triangle = 0x0010; circle = 0x0020;
              cross = 0x0040; square = 0x0080 }
$script:client = $null

function Connect-Pine {
  for ($i = 0; $i -lt 20; $i++) {
    try { $script:client = New-Object System.Net.Sockets.TcpClient('127.0.0.1', $Port); return } catch { Start-Sleep 1 }
  }
  throw "PINE did not accept a connection on port $Port; enable it in PCSX2 (Settings > Advanced > PINE)"
}

function Test-PineSetting {
  # PCSX2 rewrites its ini on exit, so an instance that was open while PINE was enabled can turn it off again.
  $ini = Join-Path (Split-Path $Exe) 'inis\PCSX2.ini'
  if (-not (Test-Path $ini)) { $ini = "$env:USERPROFILE\Documents\PCSX2\inis\PCSX2.ini" }
  if ((Test-Path $ini) -and (Select-String -Path $ini -Pattern '^EnablePINE\s*=\s*false' -Quiet)) {
    throw "PINE is disabled in $ini; enable it before booting"
  }
}

function Pine([byte]$op, [byte[]]$args_ = @()) {
  if (-not $script:client) { Connect-Pine }
  $stream = $script:client.GetStream()
  $message = [byte[]]::new(5 + $args_.Length)
  [BitConverter]::GetBytes([uint32]$message.Length).CopyTo($message, 0); $message[4] = $op; $args_.CopyTo($message, 5)
  $stream.Write($message, 0, $message.Length)
  $header = [byte[]]::new(4); $read = 0; while ($read -lt 4) { $read += $stream.Read($header, $read, 4 - $read) }
  $size = [BitConverter]::ToUInt32($header, 0); $reply = [byte[]]::new($size - 4); $read = 0
  while ($read -lt $reply.Length) { $read += $stream.Read($reply, $read, $reply.Length - $read) }
  if ($reply[0] -ne 0) { throw "PINE command $op failed" }
  return ,$reply[1..($reply.Length - 1)]
}
function Read32([uint32]$a) { $r = Pine 2 ([BitConverter]::GetBytes($a)); [BitConverter]::ToUInt32([byte[]]$r, 0) }
function Write32([uint32]$a, [uint32]$v) { Pine 6 ([BitConverter]::GetBytes($a) + [BitConverter]::GetBytes($v)) | Out-Null }

function Install-Hook {
  # PINE refuses reads until the game is running; wait for the executable's code to be in place.
  for ($i = 0; $i -lt 120; $i++) {
    try { if ((Read32 $HOOK) -eq $ORIGINAL) { break } } catch { }
    Start-Sleep -Milliseconds 500
  }
  if ((Read32 $HOOK) -ne $ORIGINAL) { throw ("unexpected instruction at hook: {0:X8}" -f (Read32 $HOOK)) }
  $code = @(0x3C010010,   # lui  $at, 0x10
            0x8C21FF00L,  # lw   $at, -0x100($at)   -> INJECT
            0x02018025,   # or   $s0, $s0, $at
            0x02002027,   # not  $a0, $s0
            0x8E430064L,  # lw   $v1, 0x64($s2)     (the replaced instruction)
            (0x08000000 -bor (($HOOK + 8) -shr 2)),  # j back past the delay slot
            0x00000000)
  Write32 $INJECT 0
  for ($i = 0; $i -lt $code.Count; $i++) { Write32 ($CAVE + 4 * $i) $code[$i] }
  Write32 $HOOK (0x08000000 -bor ($CAVE -shr 2))   # j CAVE; the original 'not $a0, $s0' runs in its delay slot
  "hook installed"
}

function Press([string]$names, [int]$ms = 120) {
  $mask = 0; foreach ($n in $names.Split('+')) { $mask = $mask -bor $BUTTONS[$n.ToLower()] }
  Write32 $INJECT $mask; Start-Sleep -Milliseconds $ms; Write32 $INJECT 0; Start-Sleep -Milliseconds 150
}

function Capture {
  Add-Type -AssemblyName System.Drawing
  if (-not ('Win' -as [type])) { Add-Type @"
using System; using System.Runtime.InteropServices;
public class Win { [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware(); }
"@ }
  [Win]::SetProcessDPIAware() | Out-Null
  $p = Get-Process pcsx2-qt | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
  $r = New-Object Win+RECT; [Win]::GetWindowRect($p.MainWindowHandle, [ref]$r) | Out-Null
  $bmp = New-Object System.Drawing.Bitmap ($r.R - $r.L), ($r.B - $r.T)
  $g = [System.Drawing.Graphics]::FromImage($bmp); $dc = $g.GetHdc()
  [Win]::PrintWindow($p.MainWindowHandle, $dc, 2) | Out-Null; $g.ReleaseHdc($dc); $g.Dispose()
  return $bmp
}

# Press a button every two seconds until the window pixel at (fx, fy), as fractions of its size, is near rgb.
function Until([string]$button, [string]$point, [string]$rgb, [int]$timeout = 90) {
  $fx, $fy = $point.Split(',') | ForEach-Object { [double]$_ }
  $want = $rgb.Split(',') | ForEach-Object { [int]$_ }
  $deadline = (Get-Date).AddSeconds($timeout)
  while ((Get-Date) -lt $deadline) {
    $bmp = Capture; $c = $bmp.GetPixel([int]($fx * ($bmp.Width - 1)), [int]($fy * ($bmp.Height - 1))); $bmp.Dispose()
    if ([math]::Abs($c.R - $want[0]) + [math]::Abs($c.G - $want[1]) + [math]::Abs($c.B - $want[2]) -le 40) { return "reached $rgb" }
    Press $button; Start-Sleep 2
  }
  throw "timed out waiting for $rgb at $point"
}

function Shot([string]$out) {
  $bmp = Capture; $bmp.Save($out); $bmp.Dispose(); "shot $out"
}


foreach ($step in $Steps.Split(';')) {
  $words = $step.Trim().Split(' ', [StringSplitOptions]::RemoveEmptyEntries)
  if (-not $words) { continue }
  switch ($words[0]) {
    'boot'  { Test-PineSetting; Start-Process -FilePath $Exe -ArgumentList @('-fastboot', '--', "`"$Iso`""); "booted" }
    'hook'  { Install-Hook }
    'wait'  { Start-Sleep -Milliseconds ([double]$words[1] * 1000) }
    'press' { Press $words[1] $(if ($words.Count -gt 2) { [int]$words[2] } else { 120 }); "pressed $($words[1])" }
    'hold'  { $mask = 0; foreach ($n in $words[1].Split('+')) { $mask = $mask -bor $BUTTONS[$n.ToLower()] }; Write32 $INJECT $mask; "holding $($words[1])" }
    'release' { Write32 $INJECT 0; "released" }
    'pad'   { $sys = Read32 0x003788E0; "pad0 connect={0:X2} direct={1:X4} push={2:X4}" -f ((Read32 ($sys + 0x268 + 0x40)) -shr 24), (Read32 ($sys + 0x268 + 0x64)), (Read32 ($sys + 0x268 + 0x68)) }
    'shot'  { Shot $words[1] }
    'until' { Until $words[1] $words[2] $words[3] $(if ($words.Count -gt 4) { [int]$words[4] } else { 90 }) }
    'save'  { Pine 9 @([byte]$words[1]) | Out-Null; "saved state $($words[1])" }
    'load'  { Pine 10 @([byte]$words[1]) | Out-Null; "loaded state $($words[1])" }
    'read'  { "{0:X8}: {1:X8}" -f [uint32]$words[1], (Read32 ([uint32]$words[1])) }
    'quit'  {
      # Close the window as a user would; fall back to ending the process if it is still running after 10 seconds.
      if ($script:client) { $script:client.Close(); $script:client = $null }
      $p = Get-Process pcsx2-qt -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
      if ($p) { $p.CloseMainWindow() | Out-Null; if (-not $p.WaitForExit(10000)) { $p.Kill(); "quit (forced)" } else { "quit" } }
      else { "not running" }
    }
    default { throw "unknown step $step" }
  }
}
