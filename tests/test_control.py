#!/usr/bin/env python3
"""Production agentctl acceptance on actual Lab6 user processes, without test hooks."""
import json
import os
import selectors
import subprocess
import time
import test_lab5 as legacy

ROOT = legacy.ROOT
OUT = ROOT / 'target/tests/control'


def build(name, **options):
    target = OUT / name
    target.mkdir(parents=True, exist_ok=True)
    flags = dict(LAB6=1, LAB6_REAPER=1, AEGIS=1, AEGIS_CONTROL=1)
    flags.update(options)
    result = subprocess.run(['make', '--no-print-directory', 'build',
        f'TARGET={target.relative_to(ROOT)}', *[f'{k}={v}' for k, v in flags.items()]],
        cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    (target / 'build.log').write_bytes(result.stdout)
    if result.returncode: raise RuntimeError(f'{name}: build failed: {result.stdout.decode()[-2000:]}')
    symbols = legacy.symbols(target / 'kernel/kernel-qemu.elf') if flags.get('PLATFORM', 'qemu') == 'qemu' else {}
    assert 'proc_test_command' not in symbols and 'pmem_test_fail_after' not in symbols
    return target


def run(name, target, harts, demo=False):
    process = subprocess.Popen([os.environ.get('QEMU', 'qemu-system-riscv64'), '-machine', 'virt',
        '-bios', os.environ.get('OPENSBI', 'default'), '-kernel', str(target / 'kernel/kernel-qemu.elf'),
        '-m', '130M', '-smp', str(harts), '-nographic'], cwd=ROOT, stdin=subprocess.PIPE,
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    output = bytearray()
    selector = selectors.DefaultSelector()
    selector.register(process.stdout, selectors.EVENT_READ)
    deadline = time.monotonic() + 15
    marker = b'contest demo PASS' if demo else b'control USER PASS'
    sent = False
    try:
        while time.monotonic() < deadline:
            for key, _ in selector.select(0.05):
                chunk = os.read(key.fileobj.fileno(), 65536)
                if not chunk: raise RuntimeError(f'{name}: QEMU exited early')
                output.extend(chunk)
            if b'panic!' in output or b'FAILED' in output or b'user fault:' in output:
                raise RuntimeError(f'{name}: {output[-1600:].decode(errors="replace")}')
            if b'lab-6 scheduler hart=' in output and not sent:
                process.stdin.write(b'control-uart\r'); process.stdin.flush(); sent = True
            if marker in output and b'control-uart\r\n' in output: break
        else: raise RuntimeError(f'{name}: timeout: {output[-1600:]!r}')
        for hart in range(harts): assert f'lab-6 scheduler hart={hart}'.encode() in output
        print(f'{name}: PASS', flush=True)
    finally:
        selector.close(); process.terminate()
        try: rest, _ = process.communicate(timeout=3)
        except subprocess.TimeoutExpired:
            process.kill(); rest, _ = process.communicate()
        output.extend(rest)
        (target / f'{name}.log').write_bytes(output)
    return str((target / f'{name}.log').relative_to(ROOT))


def toggle_check(logs):
    target = build('toggle', AEGIS_DEMO=1)
    logs.append(run('toggle-control-on', target, 2, demo=True))
    def tracked():
        return {str(p): p.stat().st_mtime_ns for p in target.rglob('*')
                if p.suffix in {'.o', '.elf', '.bin', '.h', '.ld'}}
    before = tracked()
    build('toggle', AEGIS_DEMO=1)
    assert before == tracked(), 'unchanged contest image rebuilt'
    result = subprocess.run(['make', '--no-print-directory', 'build', 'LAB6=1', 'AEGIS=1',
        'AEGIS_CONTROL=0', 'AEGIS_DEMO=0', f'TARGET={target.relative_to(ROOT)}'], cwd=ROOT,
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    (target / 'control-off-build.log').write_bytes(result.stdout)
    assert result.returncode == 0
    assert 'agent_control' not in legacy.symbols(target / 'kernel/kernel-qemu.elf')
    import test_lab6
    logs.append(test_lab6.run('toggle-control-off', target, 2))
    target = build('toggle', AEGIS_DEMO=1)
    logs.append(run('toggle-control-restored', target, 2, demo=True))


def main():
    inputs = ('demos/aegis_control.c', 'tests/control_user.c',
              'tests/test_control.py', 'tests/test_lab6.py')
    source = legacy.source_fingerprint(*inputs)
    logs = []
    for harts in (1, 2):
        for audit, success in ((1, 1), (1, 0), (0, 1)):
            for case in range(1, 7):
                name = f'hart{harts}-audit{audit}-success{success}-case{case}'
                target = build(name, CPUNUM=harts, AEGIS_AUDIT=audit, AEGIS_AUDIT_SUCCESS=success,
                               CONTROL_TEST=1, SCENARIO=case)
                logs.append(run(name, target, harts))
    for harts in (1, 2):
        for audit, success in ((1, 1), (1, 0), (0, 1)):
            name = f'demo-hart{harts}-audit{audit}-success{success}'
            target = build(name, CPUNUM=harts, AEGIS_AUDIT=audit, AEGIS_AUDIT_SUCCESS=success, AEGIS_DEMO=1)
            logs.append(run(name, target, harts, demo=True))
    build('vf2-demo', PLATFORM='vf2', AEGIS_DEMO=1)
    toggle_check(logs)
    for options in [['AEGIS_CONTROL=2'], ['AEGIS_CONTROL=1'],
                    ['LAB6=0', 'AEGIS=1', 'AEGIS_CONTROL=1'], ['CONTROL_TEST=1'],
                    ['AEGIS_DEMO=1'], ['AEGIS_DEMO=2'], ['CONTROL_TEST=2'],
                    ['AEGIS=1', 'AEGIS_CONTROL=1', 'CONTROL_TEST=1', 'LAB6_TEST=1'],
                    ['AEGIS=1', 'AEGIS_CONTROL=1', 'CONTROL_TEST=1', 'AEGIS_DEMO=1']]:
        result = subprocess.run(['make', '--no-print-directory', 'build', *options], cwd=ROOT,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        assert result.returncode, options
    assert legacy.source_fingerprint(*inputs) == source, 'sources changed during control acceptance; rerun'
    (OUT / 'summary.json').write_text(json.dumps({'result': 'PASS', 'harts': [1, 2],
        'audit_modes': ['full', 'failure-only', 'off'], 'test_hooks': False,
        'orphan_reaper': True,
        'source_sha256': source, 'logs': logs,
        'vf2': 'build only; no board execution', 'performance_claim': False}, indent=2) + '\n')
    print('Lab6 Aegis control: PASS (real user processes; no test hooks or performance claim)', flush=True)


if __name__ == '__main__': main()
