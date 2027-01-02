#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
export PATH=/usr/bin:/bin:/usr/sbin:/sbin
umask 077
key=kern.unixnu_dpu_policy
counts=kern.unixnu_dpu_counts
if ! mode=$(sysctl -n "$key" 2>/dev/null); then
  echo '当前内核没有 DPU 调度接口。没有修改任何设置。'
  exit 2
fi
if [[ ! -f kernel-uuid.txt || "$(sysctl -n kern.uuid | tr '[:lower:]' '[:upper:]')" != "$(cat kernel-uuid.txt)" ]]; then
  echo '内核 UUID 不匹配，已退出。'
  exit 3
fi
if ! sysctl -n "$counts" | grep -q ' joint='; then
  echo '此内核缺少联合提交计数。'
  exit 4
fi
setmode(){
  case "$1" in 0|1|2|4|5) ;; *) return 1;; esac
  sudo /usr/sbin/sysctl -w "$key=$1"
  [[ $(sysctl -n "$key") == "$1" ]]
}
restore(){
  if ! sudo -n /usr/sbin/sysctl -w "$key=0" || [[ $(sysctl -n "$key") != 0 ]]; then
    echo '未能自动恢复，请使用 sudo sysctl -w kern.unixnu_dpu_policy=0 或重启。' >&2
    exit 5
  fi
}
compare(){
  if pgrep -x CursorPace >/dev/null; then echo '请先退出光标节流工具。'; return 0; fi
  echo '光标将沿 Dock 往返十轮，约 52 秒，不点击。测试期间请暂停操作。'
  sudo -v
  out=$(mktemp -d "$PWD/results.XXXXXX")
  echo "日志存放在 $out"
  trap restore EXIT
  trap 'exit 130' HUP INT TERM
  i=0
  for m in 0 1 2 4 5 5 4 2 1 0; do
    setmode "$m"
    sleep 0.5
    prefix="$out/$i-$m"
    sysctl -n "$counts" > "$prefix.counts"
    ./dock 120 4 > "$prefix.log" || {
      echo '移动测试未完成。可检查终端的输入监控和辅助功能权限，或直接使用手动模式。'
      exit 6
    }
    sysctl -n "$counts" >> "$prefix.counts"
    i=$((i+1))
  done
  restore
  trap - EXIT HUP INT TERM
  /usr/bin/python3 report.py "$out" | tee "$out/结果.txt"
}
echo '已确认实验内核。模式 2、4、5 会调整显示队列，可能卡顿或黑屏。'
while :; do
  sysctl -n "$counts"
  echo '0 原调度    1 只统计    2 桌面防饥饿    4 合并光标位置    5 联合提交    a 自动对比    q 退出并恢复    k 保持当前模式退出'
  read -r -p '请选择 [0/1/2/4/5/a/q/k] ' choice || choice=q
  case "$choice" in
    0|1|2|4|5) setmode "$choice";;
    a|A) compare;;
    q|Q) if [[ $(sysctl -n "$key") != 0 ]]; then setmode 0; fi; exit 0;;
    k|K) echo "已保持模式 $(sysctl -n "$key")，重启后恢复 0。"; exit 0;;
  esac
done
