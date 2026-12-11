@echo off
setlocal

:: MeshMorpherMCP (stdio MCP bridge) - Build Script
:: Requirements: CMake 3.20+, Visual Studio 2022 and Git (nlohmann/json v3.11.3 is fetched).
:: Builds Release by default, runs the built-in self test and copies the exe into the plugin's Resources\MCP.
:: The exe is signed afterwards by Tools\Sign\SignBinaries.ps1; Pack-Mcpb.ps1 then wraps it in MeshMorpher.mcpb.

set BUILD_TYPE=%1
if "%BUILD_TYPE%"=="" set BUILD_TYPE=Release

set SCRIPT_DIR=%~dp0
set BUILD_DIR=%SCRIPT_DIR%build\%BUILD_TYPE%
set OUT_DIR=%SCRIPT_DIR%..\server

echo [MCPBridge] Configuring CMake (%BUILD_TYPE%)...
cmake -S "%SCRIPT_DIR%." -B "%BUILD_DIR%" ^
    -G "Visual Studio 17 2022" -A x64 ^
    -DCMAKE_BUILD_TYPE=%BUILD_TYPE%

if %ERRORLEVEL% neq 0 (
    echo [MCPBridge] CMake configure failed.
    exit /b 1
)

echo [MCPBridge] Building...
cmake --build "%BUILD_DIR%" --config %BUILD_TYPE% --parallel

if %ERRORLEVEL% neq 0 (
    echo [MCPBridge] Build failed.
    exit /b 1
)

set EXE=%BUILD_DIR%\%BUILD_TYPE%\MeshMorpherMCP.exe
if not exist "%EXE%" set EXE=%BUILD_DIR%\MeshMorpherMCP.exe
if not exist "%EXE%" (
    echo [MCPBridge] MeshMorpherMCP.exe not found in the build output.
    exit /b 1
)

echo [MCPBridge] Running self test...
"%EXE%" --selftest
if %ERRORLEVEL% neq 0 (
    echo [MCPBridge] Self test failed.
    exit /b 1
)

if not exist "%OUT_DIR%" mkdir "%OUT_DIR%"
copy /Y "%EXE%" "%OUT_DIR%\MeshMorpherMCP.exe" > nul
if %ERRORLEVEL% neq 0 (
    echo [MCPBridge] Could not copy the exe to %OUT_DIR%.
    exit /b 1
)

echo [MCPBridge] Build complete. %OUT_DIR%\MeshMorpherMCP.exe
endlocal
exit /b 0
