param(
  [Parameter(Mandatory = $false)]
  [ValidatePattern('^COM\d+$')]
  [string]$Port = 'COM9',

  [ValidateRange(9600, 1000000)]
  [int]$BaudRate = 115200
)

Add-Type -AssemblyName System.Windows.Forms

$actions = @{
  'HK1|COPY'  = '^c'
  'HK1|PASTE' = '^v'
  'HK1|SAVE'  = '^s'
  'HK1|UNDO'  = '^z'
}

$serial = [System.IO.Ports.SerialPort]::new($Port, $BaudRate, 'None', 8, 'One')
$serial.NewLine = "`n"
$serial.ReadTimeout = 500

try {
  $serial.Open()
  Write-Host "OLED Hub shortcut bridge is listening on $Port. Press Ctrl+C to stop."
  while ($true) {
    try {
      $line = $serial.ReadLine().Trim()
      if ($actions.ContainsKey($line)) {
        [System.Windows.Forms.SendKeys]::SendWait($actions[$line])
        Write-Host "Shortcut: $($line.Substring(4))"
      }
    } catch [System.TimeoutException] {
      continue
    }
  }
} finally {
  if ($serial.IsOpen) { $serial.Close() }
  $serial.Dispose()
}
