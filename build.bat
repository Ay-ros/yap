@echo off
rem yap.y and yap.l become y.tab.c and lex.yy.c, then yap.exe, then the page.
setlocal
cd /d "%~dp0"

"C:\msys64\usr\bin\bison.exe" --defines=y.tab.h -o y.tab.c yap.y
if errorlevel 1 exit /b 1

"C:\msys64\usr\bin\flex.exe" -o lex.yy.c yap.l
if errorlevel 1 exit /b 1

"C:\msys64\ucrt64\bin\gcc.exe" -std=c11 -Wall -Wextra -O2 -o yap.exe util.c lex.yy.c y.tab.c symtab.c codegen.c encode.c machine.c json_out.c compile.c main.c
if errorlevel 1 exit /b 1

.\yap.exe --test
if errorlevel 1 exit /b 1

node build_wasm.js
if errorlevel 1 exit /b 1
