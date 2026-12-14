@echo off
rem yap.y and yap.l become y.tab.c and lex.yy.c, then yap.exe, then the page.
setlocal EnableDelayedExpansion
cd /d "%~dp0"

set "FW="
if defined FLEX_WINDOWS if exist "%FLEX_WINDOWS%\win_bison.exe" set "FW=%FLEX_WINDOWS%"
if not defined FW if exist "C:\Flex Windows\win_bison.exe" set "FW=C:\Flex Windows"
if not defined FW (
  for /f "delims=" %%P in ('where win_bison.exe 2^>nul') do (
    if not defined FW set "FW=%%~dpP"
  )
)
if defined FW if "!FW:~-1!"=="\" set "FW=!FW:~0,-1!"
if not defined FW (
  echo Flex Windows was not found. Install it, or set FLEX_WINDOWS to its folder.
  exit /b 1
)
if not exist "%FW%\win_flex.exe" (
  echo win_flex.exe was not found in "%FW%".
  exit /b 1
)

"%FW%\win_bison.exe" --defines=y.tab.h -o y.tab.c yap.y
if errorlevel 1 exit /b 1

"%FW%\win_flex.exe" -o lex.yy.c yap.l
if errorlevel 1 exit /b 1

set "CC="
if exist "%FW%\gcc\bin\gcc.exe" (
  set "PATH=%FW%\gcc\bin;%PATH%"
  set "CC=%FW%\gcc\bin\gcc.exe"
) else if exist "C:\msys64\ucrt64\bin\gcc.exe" (
  set "CC=C:\msys64\ucrt64\bin\gcc.exe"
)
if not defined CC (
  echo gcc was not found.
  exit /b 1
)

"%CC%" -std=c11 -Wall -Wextra -O2 -o yap.exe util.c lex.yy.c y.tab.c symtab.c codegen.c encode.c machine.c json_out.c compile.c main.c
if errorlevel 1 exit /b 1

.\yap.exe --test
if errorlevel 1 exit /b 1

where node >nul 2>nul
if errorlevel 1 goto :done
if not exist "C:\msys64\ucrt64\bin\clang.exe" if not defined CLANG goto :done
node build_wasm.js
if errorlevel 1 exit /b 1

:done
echo Build finished.
exit /b 0
