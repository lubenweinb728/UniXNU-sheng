"""Summarize per-round kernel counter deltas for the sheng cursor test."""
from pathlib import Path
import re
import sys


def delta(lines, prefix, key):
    values = [int(re.search(r'(?<!\w)' + re.escape(key) + r'=(\d+)', line)[1])
              for line in lines if line.startswith(prefix)]
    if len(values) != 2:
        raise ValueError(f'Expected two samples for {prefix} {key}')
    return (values[1] - values[0]) % (1 << 32)


def report(directory):
    print("轮次 模式  普通翻转 光标提交 超100ms 桌面慢请求 调序 合并光标 联合提交 省下提交 长Fence")
    for path in sorted(directory.glob('?-?.log')):
        lines = path.read_text().splitlines()
        samples = path.with_suffix('.counts').read_text().splitlines()
        index, mode = path.stem.split('-')
        if len(samples) != 2 or any(not row.startswith(f'mode={mode} ') for row in samples):
            raise ValueError(f'Unexpected mode during {path.stem}')
        def count(name):
            return delta(samples, 'mode=', name)
        print(index, mode, delta(lines, '[dpu9 motion]', 'flip'),
              delta(lines, '[dpu9 motion]', 'cursor'), delta(lines, '[swap stats]', 'slow'),
              count('slow_base') if mode != '0' else '-', count('promoted'), count('merged'),
              count('joint'), count('saved'), delta(lines, '[direct scanout]', 'waits>=8ms'), sep='     ')
        if not any(line.startswith('sent=480 ') and int(re.search(r'delivered=(\d+)', line)[1]) > 400
                   for line in lines):
            print('本轮收到的移动事件偏少，结果可能失真。')
        if mode in ('4', '5') and not count('merged' if mode == '4' else 'joint'):
            print(f"本轮目标策略未命中。候选 {count('pairs')}，不匹配 {count('mismatch')}，"
                  f"未到期 {count('early')}，路由回退 {count('route')}。")
    print('普通翻转不等于桌面帧率。长 Fence 为 ≥8ms。模式 0 不记录分层统计。')


if __name__ == '__main__':
    report(Path(sys.argv[1]))
