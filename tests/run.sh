#!/bin/bash
# Runs both offline tests and builds a contact sheet. Needs build/full and your own copy of the game executable:
#   bash tests/run.sh path/to/BH6.exe      (or set BH6_EXE)
EXE="${1:-$BH6_EXE}"; [ -f "$EXE" ] || { echo "usage: tests/run.sh path/to/BH6.exe"; exit 2; }
EXE="$(cygpath -wa "$EXE")"
cd "$(dirname "$0")/.." && R=build/full/Release && rm -rf build/t/asi build/t/sw build/t/both && mkdir -p build/t/asi build/t/sw build/t/both
cp $R/RE6UltimateTrainer.asi build/t/asi/; printf '[Menu]\nStartOpen=1\n' > build/t/asi/RE6UltimateTrainer.ini
cp $R/RE6CharacterSwitch.asi build/t/sw/; cp $R/*.asi build/t/both/
cd build/t; rm -f hook.txt switch.txt render*.txt; X=../full/Release
timeout 60 $X/hooktest.exe "$EXE" ui > hook.txt 2>&1 &
timeout 60 $X/switchtest.exe "$EXE" ui > switch.txt 2>&1 &
timeout 60 $X/rendertest.exe 'asi\RE6UltimateTrainer.asi' asi > render.txt 2>&1 &
timeout 60 $X/rendertest.exe 'sw\RE6CharacterSwitch.asi' sw > render_switch.txt 2>&1 &
timeout 60 $X/rendertest.exe 'both\RE6UltimateTrainer.asi' both 'both\RE6CharacterSwitch.asi' > render_both.txt 2>&1 &
wait
{ grep -q "overlay attached" sw/RE6CharacterSwitch.log && echo PASS || echo "FAIL switch alone did not start"; } >> render_switch.txt
{ grep -q "stays off" both/RE6CharacterSwitch.log && ! grep -q "\] ready" both/RE6CharacterSwitch.log && grep -q "overlay attached" both/RE6UltimateTrainer.log && echo PASS || echo "FAIL both installed"; } >> render_both.txt
grep -E "FAIL|PASS" hook.txt switch.txt render*.txt; echo "checks ok: trainer $(grep -c '^ok' hook.txt), switch $(grep -c '^ok' switch.txt)"
OK=1; for f in hook switch render render_switch render_both; do grep -q "^PASS" $f.txt && ! grep -q "^FAIL" $f.txt || OK=0; done
powershell -NoProfile -Command 'Add-Type -AssemblyName System.Drawing; $o=New-Object Drawing.Bitmap 1160,1480; $g=[Drawing.Graphics]::FromImage($o); 0..3 | % { $b=[Drawing.Image]::FromFile((Resolve-Path "ui_tab$_.bmp")); $g.DrawImage($b,(New-Object Drawing.Rectangle (($_%2)*580),([int][math]::Floor($_/2)*740),580,740),(New-Object Drawing.Rectangle 30,50,580,740),"Pixel"); $b.Dispose() }; $o.Save("$pwd\sheet.png")'
[ $OK = 1 ] && echo "ALL PASS" || { echo "SOMETHING FAILED"; exit 1; }
