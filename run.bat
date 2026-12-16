@rem FILE: run.bat -- Windows script that launches the benchmark and restarts it
@rem automatically when the watchdog stops it (exit code 42).
@rem Do not display the commands while the script runs
@echo off
rem Relance automatiquement le banc d'essai si le watchdog l'a arrete (code 42).
rem Modifie le chemin du dataset ci-dessous.
rem Store the dataset folder path in the variable DATASET
set DATASET=C:\Users\%USERNAME%\Downloads\knapsack_dataset_students

rem Label marking the start of the restart loop
:loop
rem Run the benchmark on the dataset with all the algorithms
bench.exe "%DATASET%" all
rem If the exit code is 42, go back to the label and continue
if %errorlevel%==42 goto loop
rem Print "Fini." (finished)
echo Fini.
rem Keep the window open until a key is pressed
pause
