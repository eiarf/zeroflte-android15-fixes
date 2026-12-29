#!/system/bin/sh
LOG=/data/local/tmp/s6_kernel_tune.log
BAK=/data/local/tmp/s6_kernel_tune_before.txt
exec >> "$LOG" 2>&1
echo "$(date '+%Y-%m-%d %H:%M:%S') restore start"
if [ ! -f "$BAK" ]; then echo "no backup: $BAK"; exit 1; fi
while IFS='=' read -r p v; do
  [ -n "$p" ] || continue
  case "$p" in
    */queue/scheduler)
      case "$v" in
        *"[cfq]"*) v=cfq ;;
        *"[noop]"*) v=noop ;;
        *"[deadline]"*) v=deadline ;;
      esac
      ;;
  esac
  if [ -e "$p" ] && [ -w "$p" ]; then
    echo "$v" > "$p"
    echo "restored $p=$v rc=$?"
  else
    echo "skip $p"
  fi
done < "$BAK"
echo "$(date '+%Y-%m-%d %H:%M:%S') restore done"
