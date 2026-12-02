<#
.SYNOPSIS
    Builds Cyber Editor in Release and installs it for the current user, with a
    Start menu entry ("Cyber Engine") so it can be found with Windows Search.

.DESCRIPTION
    The build tree lives outside the repository. The application installs to
    %LOCALAPPDATA%\Programs\Cyber Labs\Cyber Engine (no administrator rights
    needed). It also makes .cyber files open in the editor, for the current
    user only. Run it again to update; run it with -Uninstall to remove the
    application, its Start menu entry and the .cyber file type.

.EXAMPLE
    .\scripts\install.ps1
    .\scripts\install.ps1 -Uninstall
#>
param(
    [string]$BuildDir = (Join-Path $env:LOCALAPPDATA 'Cyber Labs\Cyber Engine\Build\release'),
    [string]$InstallDir = (Join-Path $env:LOCALAPPDATA 'Programs\Cyber Labs\Cyber Engine'),
    [switch]$Uninstall
)

$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$shortcut = Join-Path ([Environment]::GetFolderPath('Programs')) 'Cyber Engine.lnk'
$exe = Join-Path $InstallDir 'CyberEditor.exe'

function Assert-NotRunning {
    $running = Get-Process -Name 'CyberEditor' -ErrorAction SilentlyContinue |
        Where-Object { $_.Path -and $_.Path -like "$InstallDir*" }
    if ($running) {
        throw "Cyber Editor is running from $InstallDir. Close it and run the script again."
    }
}

# A shell started by a packaged (MSIX) app, such as an editor's built-in
# terminal, can have its AppData writes redirected into that app's private
# package folder. The Start menu never sees a shortcut written there, so the
# install would "succeed" invisibly. Detect it with a probe file.
function Assert-RealAppData {
    $probeName = "cyber-install-probe-$PID.tmp"
    $probe = Join-Path $env:APPDATA $probeName
    Set-Content -Path $probe -Value 'probe' -Encoding ascii
    try {
        $packages = Join-Path $env:LOCALAPPDATA 'Packages'
        $redirected = Get-ChildItem $packages -Directory -ErrorAction SilentlyContinue | Where-Object {
            Test-Path (Join-Path $_.FullName "LocalCache\Roaming\$probeName")
        } | Select-Object -First 1
    }
    finally {
        Remove-Item $probe -Force -ErrorAction SilentlyContinue
    }
    if ($redirected) {
        throw ("This shell's AppData writes are redirected into the package folder of '$($redirected.Name)', " +
               'so Windows would never see the installed app. Run the script from a regular PowerShell ' +
               'window (Start menu > Windows PowerShell).')
    }
}

# .cyber files (ADR 0021) open in the editor: projects, project links, and any
# file inside a project. Registered for the current user only.
$progId = 'CyberLabs.CyberEngine.File'
$classes = 'HKCU:\Software\Classes'

function Send-AssociationChanged {
    # Explorer refreshes file icons and "Open with" after SHCNE_ASSOCCHANGED.
    if (-not ('CyberInstall.Shell' -as [type])) {
        Add-Type -Namespace CyberInstall -Name Shell -MemberDefinition @'
[System.Runtime.InteropServices.DllImport("shell32.dll")]
public static extern void SHChangeNotify(int eventId, uint flags, System.IntPtr item1, System.IntPtr item2);
'@
    }
    [CyberInstall.Shell]::SHChangeNotify(0x08000000, 0, [IntPtr]::Zero, [IntPtr]::Zero)
}

function Register-CyberFiles {
    $icon = Join-Path $InstallDir 'cyber_engine.ico'
    $iconPath = if (Test-Path $icon) { "$icon,0" } else { "$exe,0" }
    New-Item -Path "$classes\.cyber" -Force | Out-Null
    Set-ItemProperty -Path "$classes\.cyber" -Name '(default)' -Value $progId
    New-Item -Path "$classes\$progId\DefaultIcon" -Force | Out-Null
    New-Item -Path "$classes\$progId\shell\open\command" -Force | Out-Null
    Set-ItemProperty -Path "$classes\$progId" -Name '(default)' -Value 'Cyber Engine File'
    Set-ItemProperty -Path "$classes\$progId\DefaultIcon" -Name '(default)' -Value $iconPath
    Set-ItemProperty -Path "$classes\$progId\shell\open\command" -Name '(default)' -Value "`"$exe`" `"%1`""
    Send-AssociationChanged
}

function Unregister-CyberFiles {
    $extension = "$classes\.cyber"
    # Only remove the extension if it still points at us.
    if ((Test-Path $extension) -and (Get-ItemProperty -Path $extension).'(default)' -eq $progId) {
        Remove-Item $extension -Recurse -Force
    }
    if (Test-Path "$classes\$progId") { Remove-Item "$classes\$progId" -Recurse -Force }
    Send-AssociationChanged
}

Assert-RealAppData

if ($Uninstall) {
    Assert-NotRunning
    Unregister-CyberFiles
    if (Test-Path $shortcut) { Remove-Item $shortcut -Force }
    if (Test-Path $InstallDir) { Remove-Item $InstallDir -Recurse -Force }
    Write-Host "Cyber Engine removed."
    return
}

# A Visual Studio developer environment: Photon's bootstrap finds one.
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    $photon = @(
        (Join-Path $repo 'external\PhotonRenderer'),
        (Join-Path (Split-Path -Parent $repo) 'PhotonRenderer')
    ) | Where-Object { Test-Path (Join-Path $_ 'scripts\bootstrap.ps1') } | Select-Object -First 1
    if (-not $photon) {
        throw 'Photon Renderer was not found next to the engine; it provides the build environment.'
    }
    . (Join-Path $photon 'scripts\bootstrap.ps1') -Quiet
    $ErrorActionPreference = 'Stop'
}

Write-Host "Configuring $BuildDir"
cmake -S $repo -B $BuildDir -G Ninja -DCMAKE_BUILD_TYPE=Release | Out-Null
if ($LASTEXITCODE -ne 0) { throw 'CMake configuration failed.' }

Write-Host 'Building Cyber Editor (Release)'
cmake --build $BuildDir --target cyber_editor_app
if ($LASTEXITCODE -ne 0) { throw 'The build failed.' }

Assert-NotRunning
Write-Host "Installing to $InstallDir"
cmake --install $BuildDir --component CyberEditor --prefix $InstallDir | Out-Null
if ($LASTEXITCODE -ne 0 -or -not (Test-Path $exe)) { throw 'Installation failed.' }

$shell = New-Object -ComObject WScript.Shell
$link = $shell.CreateShortcut($shortcut)
$link.TargetPath = $exe
$link.WorkingDirectory = $InstallDir
$icon = Join-Path $InstallDir 'cyber_engine.ico'
$link.IconLocation = if (Test-Path $icon) { "$icon,0" } else { "$exe,0" }
$link.Description = 'Cyber Engine editor'
$link.Save()

Register-CyberFiles

Write-Host "Cyber Engine installed. Start it from the Start menu or search for 'Cyber Engine'."
Write-Host 'Double-clicking a .cyber file opens its project in Cyber Engine.'
