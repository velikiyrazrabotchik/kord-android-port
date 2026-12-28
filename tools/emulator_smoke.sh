#!/usr/bin/env bash
set +e
mkdir -p out

adb shell getprop ro.product.cpu.abilist | tee out/abilist.txt
adb shell getprop ro.dalvik.vm.native.bridge | tee -a out/abilist.txt
adb install -r apk/Kord-Android-v0.5.5-flat.apk 2>&1 | tee out/install.txt
adb shell pm grant com.pangames.kord android.permission.RECORD_AUDIO 2>&1 || true
adb shell pm list packages | grep -i kord | tee -a out/install.txt

adb logcat -c
adb shell am start -W -n com.pangames.kord/com.pangames.kord.KordFlatActivity 2>&1 | tee out/start.txt

i=0
content=0
while [ "$i" -lt 20 ]; do
  sleep 20
  i=$((i + 1))
  pid=$(adb shell pidof com.pangames.kord | tr -d '\r\n ')
  echo "=== poll $i (t=$((i * 20))s) pid=$pid ===" | tee -a out/poll.txt
  adb exec-out screencap -p > "out/screen_${i}.png"
  sz=$(stat -c%s "out/screen_${i}.png" 2>/dev/null || echo 0)
  echo "screen_${i}.png size=$sz" | tee -a out/poll.txt
  if [ -n "$pid" ]; then
    adb logcat -d -v time | grep -E "Unity|IL2CPP|OVRPlugin|Oculus|XRGeneral|Exception|CRASH|Fatal signal|DEBUG|MetaLicense|Svyaz|KordFlat" | grep -E "\( *${pid}\)|CRASH|Fatal signal|DEBUG" | tail -n 15 | tee -a out/poll.txt
  else
    echo "PROCESS DIED" | tee -a out/poll.txt
    break
  fi
  if [ "$sz" -gt 40000 ]; then
    content=$((content + 1))
  else
    content=0
  fi
  if [ "$content" -ge 3 ]; then
    echo "screen has had content for 3 polls, stopping early" | tee -a out/poll.txt
    break
  fi
done

adb shell dumpsys activity activities | grep -E "mResumedActivity|topResumedActivity|kord" | head -n 20 | tee -a out/start.txt
adb shell dumpsys window windows 2>/dev/null | grep -E "mCurrentFocus|mFocusedApp" | tee -a out/poll.txt
adb shell dumpsys meminfo com.pangames.kord 2>/dev/null | head -n 30 | tee out/meminfo.txt
adb logcat -d -v time > out/logcat.txt
ls -la out
