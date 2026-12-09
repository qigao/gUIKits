@echo off
setlocal
pushd "%~dp0\..\.."
slate install --preset release-mingw --target ned --components runtime --prefix build/ned-runtime %*
set "nedExit=%errorlevel%"
popd
exit /b %nedExit%
