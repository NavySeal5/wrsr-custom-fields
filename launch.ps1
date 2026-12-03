$game = 'D:\SteamLibrary\steamapps\common\SovietRepublic'
$loader = Join-Path $game 'tesmioloader'
$launchOptions = @{
    FilePath = Join-Path $loader 'tesmiolauncher.exe'
    WorkingDirectory = $loader
    WindowStyle = 'Hidden'
    ArgumentList = @('--game', (Join-Path $game 'SOVIET64.exe'),
                     '--dll', (Join-Path $loader 'tesmioloader.dll'), '--nogui')
}

Start-Process @launchOptions -ErrorAction Stop
