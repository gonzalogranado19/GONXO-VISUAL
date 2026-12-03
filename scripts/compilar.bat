@echo off
setlocal
rem Compila GonxoVisual en Release x64. La primera vez descarga openFrameworks.
rem Uso: doble clic, o "scripts\compilar.bat Debug" para la version de depuracion.
cd /d "%~dp0.."

set "CONFIG=%~1"
if "%CONFIG%"=="" set "CONFIG=Release"

powershell -NoProfile -ExecutionPolicy Bypass -File "scripts\setup.ps1"
if errorlevel 1 (
  echo [ERROR] No se pudieron preparar las dependencias.
  pause & exit /b 1
)

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
  echo [ERROR] No se encuentra Visual Studio. Instala Visual Studio 2022 con "Desarrollo para el escritorio con C++".
  pause & exit /b 1
)
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -requires Microsoft.Component.MSBuild -find MSBuild\**\Bin\MSBuild.exe`) do set "MSBUILD=%%i"
if not defined MSBUILD (
  echo [ERROR] No se encuentra MSBuild.exe.
  pause & exit /b 1
)

echo Compilando GonxoVisual (%CONFIG%)...
"%MSBUILD%" GonxoVisual.sln /m /p:Configuration=%CONFIG% /p:Platform=x64 /v:minimal /fl /flp:logfile=compilacion.log;verbosity=normal
if errorlevel 1 (
  echo.
  echo [ERROR] La compilacion ha fallado. Revisa compilacion.log
  pause & exit /b 1
)

echo.
echo OK. Programa en: %CD%\bin
pause
