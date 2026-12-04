@echo off
REM Builds lcutool.exe (release builder) and Setup.exe (the player's installer). vcvars first, then pushd here.
REM Linker: the default image base (no /BASE), ASLR with high entropy, DEP; version resources from version.h.
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
pushd "%~dp0"
if not exist out mkdir out
rc /nologo /fo out\lcutool.res lcutool.rc
if errorlevel 1 ( echo BUILD FAILED rc lcutool & popd & exit /b 1 )
cl /nologo /EHa /O2 /W4 /std:c++17 /utf-8 /Foout\ /Fe:out\lcutool.exe lcutool.cpp out\lcutool.res /link /DYNAMICBASE /HIGHENTROPYVA /NXCOMPAT
if errorlevel 1 ( echo BUILD FAILED lcutool & popd & exit /b 1 )
if exist setup.cpp (
  rc /nologo /fo out\setup.res setup.rc
  if errorlevel 1 ( echo BUILD FAILED rc & popd & exit /b 1 )
  cl /nologo /EHa /O2 /W4 /std:c++17 /utf-8 /DUNICODE /D_UNICODE /Foout\ /Fe:out\Setup.exe setup.cpp out\setup.res /link /SUBSYSTEM:WINDOWS /DYNAMICBASE /HIGHENTROPYVA /NXCOMPAT /MANIFEST:EMBED /MANIFESTINPUT:setup.manifest user32.lib gdi32.lib comctl32.lib shell32.lib ole32.lib advapi32.lib shlwapi.lib
  if errorlevel 1 ( echo BUILD FAILED setup & popd & exit /b 1 )
)
echo BUILD OK
popd
