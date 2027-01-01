@echo off
rem Arcade Enhanced : compilation Windows en une commande.
rem
rem   .\build.cmd            configure si besoin, compile en Release, lance les tests
rem   .\build.cmd notests    compile seulement le jeu, sans les tests (le plus rapide)
rem   .\build.cmd run        lance le jeu apres une compilation reussie
rem   .\build.cmd package    fabrique aussi le ZIP portable
rem   .\build.cmd reconfig   relance la configuration CMake (sans rien effacer)
rem
rem Les options se combinent : .\build.cmd notests run
rem Le dossier build\ n'est jamais efface : build\Release\roms et build\Release\save
rem (ROM, reglages, record) restent intacts.

setlocal EnableExtensions
cd /d "%~dp0"

set "AE_TESTS=1"
set "AE_RUN=0"
set "AE_PACKAGE=0"
set "AE_RECONFIG=0"

:args
if "%~1"=="" goto args_done
if /i "%~1"=="notests"  set "AE_TESTS=0"    & shift & goto args
if /i "%~1"=="run"      set "AE_RUN=1"      & shift & goto args
if /i "%~1"=="package"  set "AE_PACKAGE=1"  & shift & goto args
if /i "%~1"=="reconfig" set "AE_RECONFIG=1" & shift & goto args
if /i "%~1"=="help"     goto usage
if /i "%~1"=="-h"       goto usage
if /i "%~1"=="/?"       goto usage
echo Option inconnue : %~1
goto usage
:args_done

rem --- 1. Trouver CMake (sur le PATH, sinon celui de Visual Studio via vswhere) ---
set "CMAKE_EXE="
set "CTEST_EXE="
for /f "delims=" %%i in ('where cmake 2^>nul') do if not defined CMAKE_EXE set "CMAKE_EXE=%%i"
for /f "delims=" %%i in ('where ctest 2^>nul') do if not defined CTEST_EXE set "CTEST_EXE=%%i"
if defined CMAKE_EXE if defined CTEST_EXE goto have_cmake

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto no_vs
set "VS_PATH="
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS_PATH=%%i"
if not defined VS_PATH goto no_vs
set "VS_CMAKE_DIR=%VS_PATH%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin"
if not exist "%VS_CMAKE_DIR%\cmake.exe" goto no_cmake
set "CMAKE_EXE=%VS_CMAKE_DIR%\cmake.exe"
set "CTEST_EXE=%VS_CMAKE_DIR%\ctest.exe"

:have_cmake
echo CMake : %CMAKE_EXE%

rem --- 2. Configurer si le dossier build n'existe pas encore (ou sur demande) ---
rem ROM des tests de jeu (jamais versionnees) : invaders.zip pour Space Invaders,
rem pacman.zip ou puckman.zip pour Pac-Man, galaxian.zip pour Galaxian,
rem astdelux.zip pour Asteroids Deluxe, galaga.zip pour Galaga, berzerkf.zip pour Berzerk,
rem mouncrst.zip (ou mooncrst.zip) pour Moon Cresta, phoenix.zip pour Phoenix,
rem dkong.zip pour Donkey Kong, gorf.zip pour Gorf, spiders.zip pour Spiders,
rem shollow.zip pour Satan's Hollow, scramblebf.zip ou scramble.zip pour Scramble,
rem frogger.zip pour Frogger, defender.zip pour Defender,
rem dans build\Release\roms.
set "AE_ROM_FILE="
if exist "build\Release\roms\invaders.zip" set "AE_ROM_FILE=%CD%\build\Release\roms\invaders.zip"
set "AE_PACMAN_FILE="
if exist "build\Release\roms\puckman.zip" set "AE_PACMAN_FILE=%CD%\build\Release\roms\puckman.zip"
if exist "build\Release\roms\pacman.zip" set "AE_PACMAN_FILE=%CD%\build\Release\roms\pacman.zip"
set "AE_GALAXIAN_FILE="
if exist "build\Release\roms\galaxian.zip" set "AE_GALAXIAN_FILE=%CD%\build\Release\roms\galaxian.zip"
set "AE_ASTDELUX_FILE="
if exist "build\Release\roms\astdelux.zip" set "AE_ASTDELUX_FILE=%CD%\build\Release\roms\astdelux.zip"
set "AE_GALAGA_FILE="
if exist "build\Release\roms\galaga.zip" set "AE_GALAGA_FILE=%CD%\build\Release\roms\galaga.zip"
set "AE_BERZERK_FILE="
if exist "build\Release\roms\berzerk.zip" set "AE_BERZERK_FILE=%CD%\build\Release\roms\berzerk.zip"
if exist "build\Release\roms\berzerkf.zip" set "AE_BERZERK_FILE=%CD%\build\Release\roms\berzerkf.zip"
set "AE_MOONCRST_FILE="
if exist "build\Release\roms\mooncrst.zip" set "AE_MOONCRST_FILE=%CD%\build\Release\roms\mooncrst.zip"
if exist "build\Release\roms\mouncrst.zip" set "AE_MOONCRST_FILE=%CD%\build\Release\roms\mouncrst.zip"
set "AE_PHOENIX_FILE="
if exist "build\Release\roms\phoenix.zip" set "AE_PHOENIX_FILE=%CD%\build\Release\roms\phoenix.zip"
set "AE_DKONG_FILE="
if exist "build\Release\roms\dkong.zip" set "AE_DKONG_FILE=%CD%\build\Release\roms\dkong.zip"
set "AE_GORF_FILE="
if exist "build\Release\roms\gorf.zip" set "AE_GORF_FILE=%CD%\build\Release\roms\gorf.zip"
set "AE_SPIDERS_FILE="
if exist "build\Release\roms\spiders.zip" set "AE_SPIDERS_FILE=%CD%\build\Release\roms\spiders.zip"
set "AE_SHOLLOW_FILE="
if exist "build\Release\roms\shollow.zip" set "AE_SHOLLOW_FILE=%CD%\build\Release\roms\shollow.zip"
set "AE_SCRAMBLE_FILE="
if exist "build\Release\roms\scramble.zip" set "AE_SCRAMBLE_FILE=%CD%\build\Release\roms\scramble.zip"
if exist "build\Release\roms\scramblebf.zip" set "AE_SCRAMBLE_FILE=%CD%\build\Release\roms\scramblebf.zip"
set "AE_FROGGER_FILE="
if exist "build\Release\roms\frogger.zip" set "AE_FROGGER_FILE=%CD%\build\Release\roms\frogger.zip"
set "AE_DEFENDER_FILE="
if exist "build\Release\roms\defender.zip" set "AE_DEFENDER_FILE=%CD%\build\Release\roms\defender.zip"
set "AE_LLANDER_FILE="
if exist "build\Release\roms\llander.zip" set "AE_LLANDER_FILE=%CD%\build\Release\roms\llander.zip"

if "%AE_RECONFIG%"=="1" goto configure
if not exist "build\CMakeCache.txt" goto configure
rem Une ROM arrivee apres la premiere configuration : on reconfigure pour ses tests.
if not defined AE_ROM_FILE goto check_pacman
findstr /b /r /c:"AE_ROM:FILEPATH=.." "build\CMakeCache.txt" >nul 2>&1
if errorlevel 1 echo ROM Space Invaders trouvee : reconfiguration pour ses tests.& goto configure
:check_pacman
if not defined AE_PACMAN_FILE goto check_galaxian
findstr /b /r /c:"AE_PACMAN_ROM:FILEPATH=.." "build\CMakeCache.txt" >nul 2>&1
if errorlevel 1 echo ROM Pac-Man trouvee : reconfiguration pour ses tests.& goto configure
:check_galaxian
if not defined AE_GALAXIAN_FILE goto check_astdelux
findstr /b /r /c:"AE_GALAXIAN_ROM:FILEPATH=.." "build\CMakeCache.txt" >nul 2>&1
if errorlevel 1 echo ROM Galaxian trouvee : reconfiguration pour ses tests.& goto configure
:check_astdelux
if not defined AE_ASTDELUX_FILE goto check_llander
findstr /b /r /c:"AE_ASTDELUX_ROM:FILEPATH=.." "build\CMakeCache.txt" >nul 2>&1
if errorlevel 1 echo ROM Asteroids Deluxe trouvee : reconfiguration pour ses tests.& goto configure
:check_llander
if not defined AE_LLANDER_FILE goto check_galaga
findstr /b /r /c:"AE_LLANDER_ROM:FILEPATH=.." "build\CMakeCache.txt" >nul 2>&1
if errorlevel 1 echo ROM Lunar Lander trouvee : reconfiguration pour ses tests.& goto configure
:check_galaga
if not defined AE_GALAGA_FILE goto check_berzerk
findstr /b /r /c:"AE_GALAGA_ROM:FILEPATH=.." "build\CMakeCache.txt" >nul 2>&1
if errorlevel 1 echo ROM Galaga trouvee : reconfiguration pour ses tests.& goto configure
:check_berzerk
if not defined AE_BERZERK_FILE goto check_mooncrst
findstr /b /r /c:"AE_BERZERK_ROM:FILEPATH=.." "build\CMakeCache.txt" >nul 2>&1
if errorlevel 1 echo ROM Berzerk trouvee : reconfiguration pour ses tests.& goto configure
:check_mooncrst
if not defined AE_MOONCRST_FILE goto check_phoenix
findstr /b /r /c:"AE_MOONCRST_ROM:FILEPATH=.." "build\CMakeCache.txt" >nul 2>&1
if errorlevel 1 echo ROM Moon Cresta trouvee : reconfiguration pour ses tests.& goto configure
:check_phoenix
if not defined AE_PHOENIX_FILE goto check_dkong
findstr /b /r /c:"AE_PHOENIX_ROM:FILEPATH=.." "build\CMakeCache.txt" >nul 2>&1
if errorlevel 1 echo ROM Phoenix trouvee : reconfiguration pour ses tests.& goto configure
:check_dkong
if not defined AE_DKONG_FILE goto check_gorf
findstr /b /r /c:"AE_DKONG_ROM:FILEPATH=.." "build\CMakeCache.txt" >nul 2>&1
if errorlevel 1 echo ROM Donkey Kong trouvee : reconfiguration pour ses tests.& goto configure
:check_gorf
if not defined AE_GORF_FILE goto check_spiders
findstr /b /r /c:"AE_GORF_ROM:FILEPATH=.." "build\CMakeCache.txt" >nul 2>&1
if errorlevel 1 echo ROM Gorf trouvee : reconfiguration pour ses tests.& goto configure
:check_spiders
if not defined AE_SPIDERS_FILE goto check_shollow
findstr /b /r /c:"AE_SPIDERS_ROM:FILEPATH=.." "build\CMakeCache.txt" >nul 2>&1
if errorlevel 1 echo ROM Spiders trouvee : reconfiguration pour ses tests.& goto configure
:check_shollow
if not defined AE_SHOLLOW_FILE goto check_scramble
findstr /b /r /c:"AE_SHOLLOW_ROM:FILEPATH=.." "build\CMakeCache.txt" >nul 2>&1
if errorlevel 1 echo ROM Satan's Hollow trouvee : reconfiguration pour ses tests.& goto configure
:check_scramble
if not defined AE_SCRAMBLE_FILE goto check_frogger
findstr /b /r /c:"AE_SCRAMBLE_ROM:FILEPATH=.." "build\CMakeCache.txt" >nul 2>&1
if errorlevel 1 echo ROM Scramble trouvee : reconfiguration pour ses tests.& goto configure
:check_frogger
if not defined AE_FROGGER_FILE goto check_defender
findstr /b /r /c:"AE_FROGGER_ROM:FILEPATH=.." "build\CMakeCache.txt" >nul 2>&1
if errorlevel 1 echo ROM Frogger trouvee : reconfiguration pour ses tests.& goto configure
:check_defender
if not defined AE_DEFENDER_FILE goto build
findstr /b /r /c:"AE_DEFENDER_ROM:FILEPATH=.." "build\CMakeCache.txt" >nul 2>&1
if errorlevel 1 echo ROM Defender trouvee : reconfiguration pour ses tests.& goto configure
goto build

:configure
set "AE_ROM_ARG="
if defined AE_ROM_FILE set AE_ROM_ARG="-DAE_ROM=%AE_ROM_FILE%"
set "AE_PACMAN_ARG="
if defined AE_PACMAN_FILE set AE_PACMAN_ARG="-DAE_PACMAN_ROM=%AE_PACMAN_FILE%"
set "AE_GALAXIAN_ARG="
if defined AE_GALAXIAN_FILE set AE_GALAXIAN_ARG="-DAE_GALAXIAN_ROM=%AE_GALAXIAN_FILE%"
set "AE_ASTDELUX_ARG="
if defined AE_ASTDELUX_FILE set AE_ASTDELUX_ARG="-DAE_ASTDELUX_ROM=%AE_ASTDELUX_FILE%"
set "AE_LLANDER_ARG="
if defined AE_LLANDER_FILE set AE_LLANDER_ARG="-DAE_LLANDER_ROM=%AE_LLANDER_FILE%"
set "AE_GALAGA_ARG="
if defined AE_GALAGA_FILE set AE_GALAGA_ARG="-DAE_GALAGA_ROM=%AE_GALAGA_FILE%"
set "AE_BERZERK_ARG="
if defined AE_BERZERK_FILE set AE_BERZERK_ARG="-DAE_BERZERK_ROM=%AE_BERZERK_FILE%"
set "AE_MOONCRST_ARG="
if defined AE_MOONCRST_FILE set AE_MOONCRST_ARG="-DAE_MOONCRST_ROM=%AE_MOONCRST_FILE%"
set "AE_PHOENIX_ARG="
if defined AE_PHOENIX_FILE set AE_PHOENIX_ARG="-DAE_PHOENIX_ROM=%AE_PHOENIX_FILE%"
set "AE_DKONG_ARG="
if defined AE_DKONG_FILE set AE_DKONG_ARG="-DAE_DKONG_ROM=%AE_DKONG_FILE%"
set "AE_GORF_ARG="
if defined AE_GORF_FILE set AE_GORF_ARG="-DAE_GORF_ROM=%AE_GORF_FILE%"
set "AE_SPIDERS_ARG="
if defined AE_SPIDERS_FILE set AE_SPIDERS_ARG="-DAE_SPIDERS_ROM=%AE_SPIDERS_FILE%"
set "AE_SHOLLOW_ARG="
if defined AE_SHOLLOW_FILE set AE_SHOLLOW_ARG="-DAE_SHOLLOW_ROM=%AE_SHOLLOW_FILE%"
set "AE_SCRAMBLE_ARG="
if defined AE_SCRAMBLE_FILE set AE_SCRAMBLE_ARG="-DAE_SCRAMBLE_ROM=%AE_SCRAMBLE_FILE%"
set "AE_FROGGER_ARG="
if defined AE_FROGGER_FILE set AE_FROGGER_ARG="-DAE_FROGGER_ROM=%AE_FROGGER_FILE%"
set "AE_DEFENDER_ARG="
if defined AE_DEFENDER_FILE set AE_DEFENDER_ARG="-DAE_DEFENDER_ROM=%AE_DEFENDER_FILE%"
rem -A x64 seulement au premier configure : CMake refuse de changer de plateforme ensuite.
set "AE_ARCH_ARG="
if not exist "build\CMakeCache.txt" set "AE_ARCH_ARG=-A x64"
echo.
echo === Configuration ===
"%CMAKE_EXE%" -S . -B build %AE_ARCH_ARG% %AE_ROM_ARG% %AE_PACMAN_ARG% %AE_GALAXIAN_ARG% %AE_ASTDELUX_ARG% %AE_LLANDER_ARG% %AE_GALAGA_ARG% %AE_BERZERK_ARG% %AE_MOONCRST_ARG% %AE_PHOENIX_ARG% %AE_DKONG_ARG% %AE_GORF_ARG% %AE_SPIDERS_ARG% %AE_SHOLLOW_ARG% %AE_SCRAMBLE_ARG% %AE_FROGGER_ARG% %AE_DEFENDER_ARG%
if errorlevel 1 goto failed

rem --- 3. Compiler en Release ---
:build
echo.
echo === Compilation (Release) ===
rem Sans les tests, leurs programmes ne sont pas compiles non plus.
set "AE_TARGET_ARG="
if "%AE_TESTS%"=="0" set "AE_TARGET_ARG=--target arcade_enhanced"
"%CMAKE_EXE%" --build build --config Release --parallel %AE_TARGET_ARG%
if errorlevel 1 goto failed

rem --- 4. Tests ---
if "%AE_TESTS%"=="0" goto after_tests
echo.
echo === Tests ===
rem Plusieurs tests a la fois, sur la moitie des coeurs : certains attendent un
rem fil d'execution de basse priorite, qui n'avancerait pas sur un PC sature.
set /a AE_JOBS=(NUMBER_OF_PROCESSORS + 1) / 2
"%CTEST_EXE%" --test-dir build -C Release --output-on-failure --parallel %AE_JOBS%
if errorlevel 1 goto failed
:after_tests

rem --- 5. ZIP portable ---
if "%AE_PACKAGE%"=="0" goto after_package
echo.
echo === ZIP portable ===
"%CMAKE_EXE%" --build build --config Release --target package
if errorlevel 1 goto failed
:after_package

echo.
echo OK : build\Release\arcade_enhanced.exe
if "%AE_RUN%"=="1" start "" /d "%CD%\build\Release" "%CD%\build\Release\arcade_enhanced.exe"
endlocal & exit /b 0

:failed
echo.
echo ECHEC (code %errorlevel%). Voir les messages ci-dessus.
endlocal & exit /b 1

:no_vs
echo Visual Studio 2022 (ou ses Build Tools) avec le composant C++ est introuvable.
echo Installe "Desktop development with C++" depuis Visual Studio Installer.
endlocal & exit /b 1

:no_cmake
echo CMake introuvable dans "%VS_PATH%".
echo Ajoute le composant "C++ CMake tools for Windows" dans Visual Studio Installer.
endlocal & exit /b 1

:usage
echo Usage : .\build.cmd [notests] [run] [package] [reconfig]
echo   notests   compile seulement le jeu, sans les tests
echo   run       lance le jeu apres la compilation
echo   package   fabrique aussi le ZIP portable
echo   reconfig  relance la configuration CMake (rien n'est efface)
endlocal & exit /b 2
