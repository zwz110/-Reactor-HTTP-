#!/bin/bash
# 替换为你的服务进程名
PROCESS_NAME="q1"
# 替换为你的服务端口（可选）
PORT=5005

# 步骤 1：获取 PID
pid=$(ps -ef | grep $PROCESS_NAME | grep -v grep | awk '{print $2}')
if [ -z "$pid" ]; then
  pid=$(sudo lsof -i:$PORT -t)
fi

if [ -z "$pid" ]; then
  echo "❌ 未找到进程（进程名：$PROCESS_NAME，端口：$PORT），请检查服务是否启动！"
  exit 1
fi
echo "✅ 找到进程 PID：$pid"

# 步骤 2：查看进程 FD 硬限制
hard_limit=$(sudo cat /proc/$pid/limits | grep "Max open files" | awk '{print $4}')
echo "📌 进程 FD 硬限制：$hard_limit"

# 步骤 3：查看进程已使用 FD 数
used_fd=$(sudo ls -l /proc/$pid/fd | wc -l)
echo "📌 进程已使用 FD 数：$used_fd"

# 步骤 4：计算可用 FD 数
available_fd=$((hard_limit - used_fd))
echo "✅ 进程可用 FD 数：$available_fd"

# 步骤 5：查看系统级 FD 信息
sys_total=$(cat /proc/sys/fs/file-max)
sys_used=$(cat /proc/sys/fs/file-nr | awk '{print $1}')
sys_available=$((sys_total - sys_used))
echo "📌 系统总 FD 上限：$sys_total"
echo "📌 系统已使用 FD 数：$sys_used"
echo "✅ 系统可用 FD 数：$sys_available"