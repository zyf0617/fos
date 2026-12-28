#!/usr/bin/env python3
"""Lab9 observable acceptance: full integration tests (test_1..test_4) on 1/2 harts."""
import os
import re
import selectors
import subprocess
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'target/tests/lab9'


def build(name, **options):
    target = OUT / name
    target.mkdir(parents=True, exist_ok=True)
    cmd = ['make', '--no-print-directory', 'build',
           f'TARGET={target.relative_to(ROOT)}', 'LAB9=1',
           *[f'{k}={v}' for k, v in options.items()]]
    result = subprocess.run(cmd, cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    (target / 'build.log').write_bytes(result.stdout)
    if result.returncode:
        raise RuntimeError(f'{name}: build failed:\n{result.stdout.decode(errors="replace")[-2000:]}')
    return target


def run_qemu(name, target, harts, prompts=None, done_marker=b'======== test sucess ========', timeout=30):
    """prompts: list of (wait_bytes, send_bytes) tuples sent sequentially."""
    prompts = list(prompts or [])
    cmd = [
        os.environ.get('QEMU', 'qemu-system-riscv64'),
        '-machine', 'virt', '-bios', os.environ.get('OPENSBI', 'default'),
        '-kernel', str(target / 'kernel/kernel-qemu.elf'),
        '-m', '130M', '-smp', str(harts), '-nographic',
        '-drive', f'file={target / "mkfs/disk.img"},if=none,format=raw,id=x0',
        '-device', 'virtio-blk-device,drive=x0,bus=virtio-mmio-bus.0',
    ]
    proc = subprocess.Popen(cmd, cwd=ROOT, stdin=subprocess.PIPE,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    selector = selectors.DefaultSelector()
    selector.register(proc.stdout, selectors.EVENT_READ)
    output = bytearray()
    prompt_idx = 0
    deadline = time.monotonic() + timeout
    try:
        while time.monotonic() < deadline:
            for key, _ in selector.select(0.05):
                chunk = os.read(key.fileobj.fileno(), 65536)
                if not chunk:
                    raise RuntimeError(f'{name}: QEMU exited early:\n{output.decode(errors="replace")[-2000:]}')
                output.extend(chunk)
            if b'panic!' in output:
                raise RuntimeError(f'{name}: panic!\n{output.decode(errors="replace")[-2000:]}')
            if b'======== test fail' in output:
                raise RuntimeError(f'{name}: test failed:\n{output.decode(errors="replace")[-2000:]}')
            while prompt_idx < len(prompts) and prompts[prompt_idx][0] in output:
                _, data = prompts[prompt_idx]
                proc.stdin.write(data)
                proc.stdin.flush()
                prompt_idx += 1
            if prompt_idx == len(prompts) and done_marker in output:
                break
        else:
            raise RuntimeError(
                f'{name}: timeout waiting for {done_marker!r} (prompt {prompt_idx}/{len(prompts)})\n'
                f'{output.decode(errors="replace")[-2000:]}'
            )
    finally:
        selector.close()
        proc.terminate()
        try:
            rest, _ = proc.communicate(timeout=3)
        except subprocess.TimeoutExpired:
            proc.kill()
            rest, _ = proc.communicate()
        output.extend(rest)
        (target / f'{name}.log').write_bytes(output)
    return output.decode(errors='replace')


def check_test1(text, name):
    assert 'get 4 argument:' in text, f'{name}: missing argc'
    for i, val in enumerate(('test_1', '111', '222', '333')):
        assert f'arg {i} = {val}' in text, f'{name}: missing arg {i}={val}'
    assert 'OUTPUT: hello lab9' in text, f'{name}: missing stdout echo'
    assert 'ERROR: hello lab9' in text, f'{name}: missing stderr echo'


def check_test2(text, name):
    assert 'file root: type = dir' in text, f'{name}: missing root fstat'
    expected_abc = ''.join(f'{i}:ABCDEFGHIJKLMNOPQRST ' for i in range(500))
    assert f'file ABC.txt: type = data, inum = 5, nlink = 1, size = {len(expected_abc)}, offset = {len(expected_abc)}' in text \
        or f'file ABC.txt: type = data,' in text and f'size = {len(expected_abc)}' in text, \
        f'{name}: ABC.txt fstat mismatch'
    assert f'read data = {expected_abc[-50:]}' in text, f'{name}: ABC.txt tail mismatch'
    for entry in ('ABC.txt', 'test_1', 'test_2', 'test_3', 'test_4', 'dev'):
        assert f'name = {entry}' in text, f'{name}: missing root entry {entry}'


def check_test3(text, name):
    for cwd in ('/', '/new_workdir', '/new_workdir/2025_12_22/19:00'):
        assert re.search(rf'^{re.escape(cwd)}\r?$', text, re.M), f'{name}: missing cwd {cwd}'
    assert 'read data = hello world!' in text, f'{name}: hello.txt read mismatch'
    assert re.search(r'file hello\.txt: type = data, inum = \d+, nlink = 2, size = 12, offset = 12', text), \
        f'{name}: hello.txt nlink/size mismatch'
    dirs = text.split('directory root:')
    assert len(dirs) == 3, f'{name}: expected 2 root listings, got {len(dirs) - 1}'
    assert 'name = link.txt' in dirs[1] and 'name = new_workdir' in dirs[1], f'{name}: missing before unlink'
    assert 'name = link.txt' not in dirs[2] and 'name = new_workdir' not in dirs[2], f'{name}: still present after unlink'


def check_test4(text, name):
    for dev in ('stdin', 'stdout', 'stderr', 'zero', 'null', 'gpt0'):
        assert f'name = {dev}' in text, f'{name}: missing /dev/{dev}'
    assert ('0 ' * 32) in text, f'{name}: /dev/zero output mismatch'
    assert 'Hi, I am gpt0!' in text, f'{name}: Q1 answer mismatch'
    assert re.search(r'Your procid is \d+ and name is test_4\.', text), f'{name}: Q2 answer mismatch'
    assert re.search(r'We have \d+ free pages in kernel space, \d+ free pages in user space!', text), \
        f'{name}: Q3 answer mismatch'
    assert 'Thanks for your kind words!' in text, f'{name}: Q4 answer mismatch'


def main():
    specs = [
        ('test_1', [(b'INPUT: ', b'hello lab9\r')], check_test1),
        ('test_2', [], check_test2),
        ('test_3', [], check_test3),
        ('test_4', [
            (b'Q1: ', b'Hello\r'),
            (b'Q2: ', b'Guess who I am\r'),
            (b'Q3: ', b'How many free memory left\r'),
            (b'Q4: ', b'Good job\r'),
        ], check_test4),
    ]

    for harts in (1, 2):
        for test_name, prompts, checker in specs:
            name = f'hart{harts}-{test_name}'
            t = build(name, LAB9_TEST_NAME=test_name, CPUNUM=harts)
            out = run_qemu(name, t, harts, prompts=prompts)
            checker(out, name)
            print(f'{name}: PASS', flush=True)

    # Default production build smoke test (runs test_1)
    name = 'production-hart2'
    t = build(name, CPUNUM=2)
    out = run_qemu(name, t, 2, prompts=[(b'INPUT: ', b'hello lab9\r')])
    check_test1(out, name)
    print(f'{name}: PASS', flush=True)

    print('ALL LAB 9 TESTS PASSED')


if __name__ == '__main__':
    main()
