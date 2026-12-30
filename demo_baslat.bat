@echo off
rem Canli ag ekranini acar (cift tiklayin). Sayfa kapatilinca program da kapanir.
cd /d "%~dp0"
python -c "import serial" 2>nul || (echo Python ya da pyserial bulunamadi. Kurmak icin: python -m pip install pyserial & pause & exit /b 1)
start "" pythonw tools\demo.py
