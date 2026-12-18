@echo off
rem Compilation locale de QMix (Windows) : Visual Studio 2022 (C++) + CMake
cd /d "%~dp0"
cmake -B build -G "Visual Studio 17 2022" -A x64 || goto :err
cmake --build build --config Release --parallel || goto :err
echo.
echo OK : build\Qmix_artefacts\Release\VST3\QMix.vst3
echo Copier ce dossier dans C:\Program Files\Common Files\VST3
pause
exit /b 0
:err
echo ECHEC de la compilation
pause
exit /b 1
