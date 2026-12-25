@echo off
chcp 65001 >nul
title 智慧長照 實機資料網頁
cd /d "%~dp0"
where node >nul 2>nul
if errorlevel 1 (
  echo 找不到 Node.js，請先到 https://nodejs.org 安裝。
  pause
  exit /b 1
)
node server.js %*
pause
