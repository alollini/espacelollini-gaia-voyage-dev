@echo off
rem GaiaVoyage - Windows : installation pour cet utilisateur, sans droits d'administrateur.
rem Copie ce dossier dans %LOCALAPPDATA%\Programs\GaiaVoyage, y fait GaiaVoyage.scr (l'economiseur) a cote de
rem GaiaVoyage.exe (l'app d'essai, ajoutee au menu Demarrer), puis ouvre les parametres de l'economiseur de
rem Windows avec GaiaVoyage choisi. Les reglages precedents sont gardes a part (reglages.ancien.txt).
setlocal
set "SRC=%~dp0"
set "DEST=%LOCALAPPDATA%\Programs\GaiaVoyage"
if not exist "%SRC%GaiaVoyage.exe" goto incomplet
if not exist "%SRC%Donnees\ciel.bin" goto incomplet
if not exist "%DEST%" mkdir "%DEST%"
if exist "%DEST%\reglages.txt" copy /y "%DEST%\reglages.txt" "%DEST%\reglages.ancien.txt" >nul
robocopy "%SRC%." "%DEST%" /E /NFL /NDL /NJH /NJS /NP >nul
if errorlevel 8 goto copie
copy /y "%DEST%\GaiaVoyage.exe" "%DEST%\GaiaVoyage.scr" >nul
rem fichiers venus d'Internet : marque retiree (sinon Windows peut bloquer l'economiseur)
powershell -NoProfile -ExecutionPolicy Bypass -Command "Get-ChildItem -LiteralPath $env:DEST -Recurse | Unblock-File" >nul 2>&1
powershell -NoProfile -ExecutionPolicy Bypass -Command "$s=(New-Object -ComObject WScript.Shell).CreateShortcut([Environment]::GetFolderPath('Programs')+'\GaiaVoyage.lnk');$s.TargetPath=$env:DEST+'\GaiaVoyage.exe';$s.WorkingDirectory=$env:DEST;$s.Save()" >nul 2>&1
echo GaiaVoyage est installe dans %DEST%
echo App d'essai : menu Demarrer, GaiaVoyage (Echap pour quitter).
for %%I in ("%DEST%\GaiaVoyage.scr") do set "COURT=%%~sI"
rundll32.exe desk.cpl,InstallScreenSaver %COURT%
echo Economiseur choisi : les parametres de l'economiseur de Windows sont ouverts (Apercu pour l'essayer).
pause
exit /b 0
:incomplet
echo Paquet incomplet (GaiaVoyage.exe ou Donnees\ciel.bin manque) : telecharger a nouveau la version Windows.
pause
exit /b 1
:copie
echo Copie impossible vers %DEST%
pause
exit /b 1
