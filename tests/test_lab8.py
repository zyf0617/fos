#!/usr/bin/env python3
"""Lab8 observable acceptance: inode lifecycle, indirect R/W, dentry, and path lookup."""
import os
import re
import selectors
import subprocess
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'target/tests/lab8'


def build(name, **options):
    target = OUT / name
    target.mkdir(parents=True, exist_ok=True)
    cmd = ['make', '--no-print-directory', 'build',
           f'TARGET={target.relative_to(ROOT)}', 'LAB8=1',
           *[f'{k}={v}' for k, v in options.items()]]
    result = subprocess.run(cmd, cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    (target / 'build.log').write_bytes(result.stdout)
    if result.returncode:
        raise RuntimeError(f'{name}: build failed:\n{result.stdout.decode(errors="replace")[-2000:]}')
    return target


def run_qemu(name, target, harts, done_marker, timeout=120):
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
    deadline = time.monotonic() + timeout
    try:
        while time.monotonic() < deadline:
            for key, _ in selector.select(0.05):
                chunk = os.read(key.fileobj.fileno(), 65536)
                if not chunk:
                    raise RuntimeError(f'{name}: QEMU exited early:\n{output.decode(errors="replace")[-1500:]}')
                output.extend(chunk)
            if b'panic!' in output:
                raise RuntimeError(f'{name}: panic!\n{output.decode(errors="replace")[-2000:]}')
            if done_marker in output:
                break
        else:
            raise RuntimeError(f'{name}: timeout waiting for {done_marker!r}\n{output.decode(errors="replace")[-2000:]}')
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


def check_case1(text, name):
    bitmaps = [s.split() for s in re.findall(r'inode bitmap alloced bits:\r?\n(.*?)over!', text, re.S)]
    assert bitmaps == [['0', '1', '2'], ['0', '1', '2', '3', '4'], ['0', '1', '2', '4'], ['0', '1', '2']], \
        f'{name}: unexpected bitmaps {bitmaps}'
    assert 'inode root:' in text and 'type = DIR' in text, f'{name}: missing root inode'
    assert 'inode dir:' in text and 'inode data:' in text, f'{name}: missing created inodes'


def check_case2(text, name):
    assert 'read data: 1 2 3 4 5 6 7 8 9 0' in text, f'{name}: small read mismatch'
    assert 'size = 10496400' in text, f'{name}: big file size mismatch'
    assert 'read data: ' in text, f'{name}: big read missing'
    # Last 8 bytes of 600 * 17494 = 10496400 -> (10496400 % 17494) == 0, last 8 bytes end at offset 17494 % 8 = 6
    m = re.search(r'read data: ([A-H]{8})', text)
    assert m, f'{name}: missing 8-byte big readback'
    expected = ''.join(chr(ord('A') + ((17494 - 8 + i) % 8)) for i in range(8))
    assert m.group(1) == expected, f'{name}: big read got {m.group(1)!r}, expected {expected!r}'
    bitmaps = [s.split() for s in re.findall(r'inode bitmap alloced bits:\r?\n(.*?)over!', text, re.S)]
    assert bitmaps == [['0', '1', '2']], f'{name}: leaked inodes {bitmaps}'


def check_case3(text, name):
    assert 'read data: ABCDEFGHI' in text, f'{name}: ABCD.txt read mismatch'
    assert 'read data: abcdefghi' in text, f'{name}: abcd.txt read mismatch'
    assert 'new dentry offset = 256' in text, f'{name}: unexpected new dentry offset'
    assert 'new dentry inode_num = 3' in text, f'{name}: unexpected new dentry inum'
    assert text.count('name = new_dir') == 1, f'{name}: new_dir should appear once (before delete)'


def check_case4(text, name):
    assert 'get a name = file.txt' in text, f'{name}: wrong parent basename'
    assert 'inode file.txt:' in text and 'inode aaabb:' in text, f'{name}: missing inode prints'
    assert 'read data: This is file context!' in text, f'{name}: file content mismatch'


def main():
    checkers = {
        1: check_case1,
        2: check_case2,
        3: check_case3,
        4: check_case4,
    }
    for harts in (1, 2):
        for case in (1, 2, 3, 4):
            name = f'hart{harts}-case{case}'
            t = build(name, LAB8_TEST=1, SCENARIO=case, CPUNUM=harts)
            out = run_qemu(name, t, harts, f'lab-8 test-{case} DONE'.encode())
            checkers[case](out, name)
            print(f'{name}: PASS', flush=True)

    name = 'production-hart2'
    t = build(name, CPUNUM=2)
    out = run_qemu(name, t, 2, b'hello, world!')
    assert 'disk layout information:' in out, f'{name}: missing disk layout'
    print(f'{name}: PASS', flush=True)

    print('ALL LAB 8 TESTS PASSED')


if __name__ == '__main__':
    main()
