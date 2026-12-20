"""汇总固定输入源的测试结果，CPU 百分比以单核为基准。"""
import re
import statistics
import sys
from pathlib import Path


def summarize(path):
    data = Path(path).read_text()
    times, pss, rows, counters = [], [], [], []
    lines = iter(data.splitlines())
    for line in lines:
        if line.startswith("sample "):
            _, number, timestamp, source = line.split()
            if source != "23" or int(number) != len(times):
                raise ValueError("输入源异常或采样不连续")
            times.append(float(timestamp))
            processes = [list(map(int, next(lines).split())) for _ in range(3)]
            if not rows:
                pids = [p[0] for p in processes]
            if pids != [p[0] for p in processes]:
                raise ValueError("进程编号变化")
            app, server, player = processes
            rows.append([sum(app[1:3]), sum(app[3:5]), sum(app[1:]),
                         sum(server[1:3]), sum(player[1:3])])
        elif "TOTAL PSS:" in line:
            pss.append(int(line.split("TOTAL PSS:")[1].split()[0]) / 1024)
        elif re.fullmatch(r"\d+ \d+ \d+ \d+", line):
            counters.append(list(map(int, line.split())))
    if len(times) != 31 or times[-1] - times[0] < 300 or not pss:
        raise ValueError("五分钟采样不完整")
    print(path, f"{times[-1]-times[0]:.2f}s", "PSS 内存平均值和峰值（MiB）", round(statistics.mean(pss), 2),
          round(max(pss), 2), "采样序列", [round(v, 1) for v in pss])
    for name, ticks in zip(("app", "children", "combined", "system_server", "tvplayer"), zip(*rows)):
        # 设备 CLK_TCK 为 100，每秒时钟滴答数即单核占用百分比。
        avg = (ticks[-1] - ticks[0]) / (times[-1] - times[0])
        peak = max((b-a)/(v-u) for a, b, u, v in zip(ticks, ticks[1:], times, times[1:]))
        print(name, f"平均 {avg:.2f}% 峰值 {peak:.2f}%")
    if len(counters) < 2 or counters[-1][0] - counters[0][0] < 299000:
        raise ValueError("监测计数不完整")
    millis, count, chars, read_ms = [b-a for a, b in zip(counters[0], counters[-1])]
    print(f"{millis} ms, {count} 次读取，{count*60000/millis:.2f} 次读取/分钟，"
          f"{chars*1000/millis:.0f} 字符/秒，{read_ms*1000/millis:.2f} 毫秒查询时间/秒")


if __name__ == "__main__":
    for path in sys.argv[1:]:
        summarize(path)
