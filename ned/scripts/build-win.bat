@echo off
setlocal
pushd "%~dp0\..\.."
slate build --preset release-mingw --targets ned ned_embed %*
set "nedExit=%errorlevel%"
popd
exit /b %nedExit%
