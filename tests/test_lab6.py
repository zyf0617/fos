#!/usr/bin/env python3
"""Lab6 observable acceptance: actual user traps, 1/2 hart, and rollback."""
import argparse
import json
import os
import re
import selectors
import subprocess
import time
import test_lab5 as old

ROOT = old.ROOT
OUT = ROOT / 'target/tests/lab6'
MARKERS = {
    1: [b'proczero: hello world!'],
    2: [b'level-3!'],
    3: [b'child heap/stack/mmap PASS', b'parent isolation/int32 wait PASS'],
    4: [b'other runnable progressed', b'Child exit!'],
    5: [b'wait retry/user fault/resource recovery PASS', b'-2147483648 int32 print PASS'],
    6: [b'32 slots/exhaustion/reuse PASS'],
    7: [b'preemption/registers/sleeplock PASS'],
    8: [b'fork allocation rollback PASS', b'orphan adoption/reap PASS'],
    9: [b'first fault retained ZOMBIE PASS'],
    10: [b'init/orphan pages and slots reclaimed PASS', b'live-parent wait and post-init slot reuse PASS'],
    11: [b'init/orphan pages and slots reclaimed PASS', b'live-parent wait and post-init slot reuse PASS'],
    12: [b'reaper empty/resource recovery PASS', b'ticks = 3'],
}


def build(name, **options):
    target = OUT / name
    target.mkdir(parents=True, exist_ok=True)
    result = subprocess.run(['make', '--no-print-directory', 'build',
                             f'TARGET={target.relative_to(ROOT)}', 'LAB6=1',
                             *[f'{k}={v}' for k, v in options.items()]], cwd=ROOT,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    (target / 'build.log').write_bytes(result.stdout)
    if result.returncode:
        raise RuntimeError(f'{name}: build failed: {result.stdout.decode()[-1500:]}')
    return target


def run(name, target, harts, scenario=0):
    process = subprocess.Popen([os.environ.get('QEMU', 'qemu-system-riscv64'),
        '-machine', 'virt', '-bios', os.environ.get('OPENSBI', 'default'),
        '-kernel', str(target / 'kernel/kernel-qemu.elf'), '-m', '130M',
        '-smp', str(harts), '-nographic'], cwd=ROOT, stdin=subprocess.PIPE,
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    selector = selectors.DefaultSelector()
    selector.register(process.stdout, selectors.EVENT_READ)
    output = bytearray()
    deadline = time.monotonic() + 15
    markers = MARKERS[scenario] + [b'lab-6 USER PASS'] if scenario else [b'lab-6 fork/sleep/wait demo PASS']
    if scenario == 12: markers = MARKERS[scenario]
    sent = False
    try:
        while time.monotonic() < deadline:
            for key, _ in selector.select(0.05):
                chunk = os.read(key.fileobj.fileno(), 65536)
                if not chunk: raise RuntimeError(f'{name}: QEMU exited early')
                output.extend(chunk)
            if b'panic!' in output or b'FAILED' in output:
                raise RuntimeError(f'{name}: assertion: {output[-1500:].decode(errors="replace")}')
            if b'lab-6 scheduler hart=' in output and not sent:
                process.stdin.write(b'lab6-uart\r')
                process.stdin.flush()
                sent = True
            if all(m in output for m in markers) and b'lab6-uart\r\n' in output:
                break
        else:
            raise RuntimeError(f'{name}: timeout, missing {[m for m in markers if m not in output]}; {output[-1500:]!r}')
        for hart in range(harts):
            assert f'lab-6 scheduler hart={hart}'.encode() in output, name
        if scenario == 2:
            assert [output.count(f'level-{i}!'.encode()) for i in (1, 2, 3)] == [1, 2, 4], name
        if scenario == 4:
            assert output.index(b'other runnable progressed') < output.index(b'Ready to exit!'), name
        if scenario == 12:
            assert output.index(b'reaper empty/resource recovery PASS') < output.index(b'ticks = 3'), name
        if scenario in (5, 9, 11):
            assert b'cause=0x000000000000000d' in output, name
            if scenario == 5: assert b'cause=0x0000000000000002' in output, name
        else:
            assert b'user fault:' not in output, name
        if scenario == 7:
            # 无yield的用户循环和可抢占内核循环均实际经历timer；1hart也应交替。
            assert output[:output.index(b'lab-6 worker USER DONE')].count(b'lab-6 worker START') == 4, name
            match = re.search(rb'harts=([0-9a-f]+) user-preempt=(\d+) kernel-preempt=(\d+) migrations=(\d+) lock-waits=(\d+)', output)
            assert match, name
            mask = int(match[1], 16)
            user, kernel, migration, waits = map(int, match.groups()[1:])
            assert mask == (1 << harts) - 1 and user > 4 and kernel > 0 and waits > 0, match.groups()
            if harts == 2: assert migration > 0, match.groups()
        print(f'{name}: PASS', flush=True)
    finally:
        selector.close()
        process.terminate()
        try: rest, _ = process.communicate(timeout=3)
        except subprocess.TimeoutExpired:
            process.kill()
            rest, _ = process.communicate()
        output.extend(rest)
        (target / f'{name}.log').write_bytes(output)
    return str((target / f'{name}.log').relative_to(ROOT))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--scenario', type=int, choices=range(1, 13))
    args = parser.parse_args()
    inputs = ('tests/lab6_user.c', 'tests/rr_context.S', 'tests/test_lab6.py')
    source = old.source_fingerprint(*inputs)
    logs = []
    for harts in (1, 2):
        for scenario in ([args.scenario] if args.scenario else range(1, 13)):
            name = f'hart{harts}-case{scenario}'
            target = build(name, LAB6_TEST=1, SCENARIO=scenario, CPUNUM=harts,
                           LAB6_REAPER=int(scenario in (10, 11, 12)))
            logs.append(run(name, target, harts, scenario))
    if args.scenario:
        assert old.source_fingerprint(*inputs) == source, 'sources changed during scenario acceptance; rerun'
        return
    for harts in (1, 2):
        name = f'production-hart{harts}'
        target = build(name, CPUNUM=harts)
        symbols = old.symbols(target / 'kernel/kernel-qemu.elf')
        assert 'proc_test_command' not in symbols and 'pmem_test_fail_after' not in symbols
        logs.append(run(name, target, harts))
    # Optional protection follows the new ABI and retains budgets until wait.
    for scenario in (5, 6, 7, 8):
        name = f'aegis-case{scenario}'
        target = build(name, LAB6_TEST=1, SCENARIO=scenario, AEGIS=1)
        logs.append(run(name, target, 2, scenario))
    for harts in (1, 2):
        for scenario in (10, 11, 12):
            name = f'reaper-aegis-hart{harts}-case{scenario}'
            target = build(name, LAB6_TEST=1, SCENARIO=scenario, CPUNUM=harts,
                           LAB6_REAPER=1, AEGIS=1)
            logs.append(run(name, target, harts, scenario))
    # Reuse one output directory across test/production, 1/2 hart and old/new ABI.
    name = 'toggle'
    target = build(name, LAB6_TEST=1, SCENARIO=1, CPUNUM=1)
    logs.append(run('toggle-test', target, 1, 1))
    target = build(name, CPUNUM=2)
    symbols = old.symbols(target / 'kernel/kernel-qemu.elf')
    assert 'proc_test_command' not in symbols and 'pmem_test_fail_after' not in symbols
    logs.append(run('toggle-production', target, 2))
    tracked = lambda: {str(p): p.stat().st_mtime_ns for p in target.rglob('*')
                       if p.suffix in {'.o', '.elf', '.bin', '.h', '.ld'}}
    before = tracked()
    build(name, CPUNUM=2)
    assert tracked() == before, 'unchanged Lab6 build rebuilt outputs'
    target = build(name, CPUNUM=2, LAB6_REAPER=1)
    assert b'reaper: not on scheduler stack' in (target / 'kernel/kernel-qemu.elf').read_bytes()
    logs.append(run('toggle-reaper-on', target, 2))
    target = build(name, CPUNUM=2, LAB6_REAPER=0)
    assert b'reaper: not on scheduler stack' not in (target / 'kernel/kernel-qemu.elf').read_bytes()
    logs.append(run('toggle-reaper-off', target, 2))
    legacy = subprocess.run(['make', '--no-print-directory', 'build', 'LAB6=0',
                             f'TARGET={target.relative_to(ROOT)}'], cwd=ROOT,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    (target / 'legacy-build.log').write_bytes(legacy.stdout)
    assert legacy.returncode == 0 and 'proc_scheduler' not in old.symbols(target / 'kernel/kernel-qemu.elf')
    old.run('toggle-legacy', target, [b'lab-5 demo PASS', b'ticks = 3'])
    target = build(name, CPUNUM=2)
    logs.append(run('toggle-restored', target, 2))
    build('vf2-production', PLATFORM='vf2')
    build('vf2-aegis', PLATFORM='vf2', AEGIS=1)
    build('vf2-reaper', PLATFORM='vf2', LAB6_REAPER=1, AEGIS=1)
    for options in [['CPUNUM=0'], ['CPUNUM=3'], ['CPUNUM=1 2'], ['LAB6=2'],
                    ['LAB6='], ['LAB6=0 1'], ['LAB6=1', 'PROC_LIFECYCLE=1'],
                    ['LAB6=1', 'LAB5_TEST=1'], ['LAB6_TEST=2'],
                    ['LAB6=0', 'LAB6_TEST=1'], ['LAB6_REAPER=2'], ['LAB6_REAPER='],
                    ['LAB6_REAPER=0 1'], ['LAB6=0', 'LAB6_REAPER=1']]:
        result = subprocess.run(['make', '--no-print-directory', 'build', *options],
                                cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        assert result.returncode, options
    assert old.source_fingerprint(*inputs) == source, 'sources changed during Lab6 acceptance; rerun'
    assert len(logs) == len(set(logs)) and all((ROOT / log).is_file() for log in logs), 'missing/overwritten run logs'
    (OUT / 'summary.json').write_text(json.dumps({'result': 'PASS', 'source_sha256': source,
        'course_commit': '7effc11729eaeb2231d49f0cdcf41619da5e9ca4',
        'harts': [1, 2], 'cases': list(MARKERS), 'logs': logs,
        'vf2': 'build only; no board execution'}, indent=2) + '\n')
    print('Lab6 acceptance: PASS (QEMU 1/2 hart; VF2 build only)', flush=True)


if __name__ == '__main__':
    main()
