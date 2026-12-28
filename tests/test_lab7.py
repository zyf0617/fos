#!/usr/bin/env python3
"""Lab7 observable acceptance: superblock, bitmap, and buffer LRU on 1/2 harts."""
import os
import re
import selectors
import subprocess
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'target/tests/lab7'


def build(name, **options):
    target = OUT / name
    target.mkdir(parents=True, exist_ok=True)
    cmd = ['make', '--no-print-directory', 'build',
           f'TARGET={target.relative_to(ROOT)}', 'LAB7=1',
           *[f'{k}={v}' for k, v in options.items()]]
    result = subprocess.run(cmd, cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    (target / 'build.log').write_bytes(result.stdout)
    if result.returncode:
        raise RuntimeError(f'{name}: build failed:\n{result.stdout.decode(errors="replace")[-2000:]}')
    return target


def run_qemu(name, target, harts, done_marker, timeout=20):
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


def check_superblock(text, name):
    assert 'disk layout information:' in text, f'{name}: missing disk layout'
    assert '1. super block:  block[0]' in text, f'{name}: missing sb'
    assert '2. inode bitmap: block[1 - 2]' in text, f'{name}: bad inode bitmap layout'
    assert '3. inode region: block[3 - 1026]' in text, f'{name}: bad inode region layout'
    assert '4. data bitmap:  block[1027 - 1066]' in text, f'{name}: bad data bitmap layout'
    assert '5. data region:  block[1067 - 1311786]' in text, f'{name}: bad data region layout'
    assert 'block size = 4096 Byte' in text and 'total inode = 65536' in text, f'{name}: bad sb stats'
    assert 'hello, world!' in text, f'{name}: missing hello, world!'


def check_bitmap(text, name):
    data_sections = re.findall(r'data bitmap alloced bits:\r?\n(.*?)over!', text, re.S)
    inode_sections = re.findall(r'inode bitmap alloced bits:\r?\n(.*?)over!', text, re.S)
    assert len(data_sections) == 3, f'{name}: expected 3 data bitmap dumps, got {len(data_sections)}'
    assert len(inode_sections) == 2, f'{name}: expected 2 inode bitmap dumps, got {len(inode_sections)}'

    all20 = [str(1067 + i) for i in range(20)]
    odd20 = [str(1067 + i) for i in range(1, 20, 2)]
    assert data_sections[0].split() == all20, f'{name}: data[0]={data_sections[0]!r}'
    assert data_sections[1].split() == odd20, f'{name}: data[1]={data_sections[1]!r}'
    assert data_sections[2].split() == [], f'{name}: data[2]={data_sections[2]!r}'

    inodes20 = [str(i) for i in range(20)]
    assert inode_sections[0].split() == inodes20, f'{name}: inode[0]={inode_sections[0]!r}'
    assert inode_sections[1].split() == [], f'{name}: inode[1]={inode_sections[1]!r}'


def parse_states(text):
    states = {}
    parts = re.split(r'state-(\d+)\s+buffer_cache information:\r?\n', text)
    for i in range(1, len(parts) - 1, 2):
        idx = int(parts[i])
        body = parts[i + 1]
        active_m = re.search(r'1\.active list:\r?\n(.*?)over!', body, re.S)
        inactive_m = re.search(r'2\.inactive list:\r?\n(.*?)over!', body, re.S)
        assert active_m and inactive_m, f'state-{idx}: missing lists'
        pat = re.compile(r'buffer (\d+)\(ref = (\d+)\): page\(pa = (0x[0-9a-f]+)\) -> block\[(-?\d+)\]')
        active = [(int(a), int(r), p, int(b)) for a, r, p, b in pat.findall(active_m.group(1))]
        inactive = [(int(a), int(r), p, int(b)) for a, r, p, b in pat.findall(inactive_m.group(1))]
        states[idx] = (active, inactive)
    return states


def check_buffer(text, name):
    assert 'write data: ABCDEFGH' in text, f'{name}: missing write data'
    assert 'read data: ABCDEFGH' in text, f'{name}: missing read data'
    states = parse_states(text)
    assert set(states.keys()) == {1, 2, 3, 4, 5, 6}, f'{name}: states={sorted(states.keys())}'

    # state-1: 0 active, 8 inactive (block 0 cached from sb read at head)
    assert len(states[1][0]) == 0 and len(states[1][1]) == 8, f'{name}: state-1 counts'
    assert states[1][1][0][3] == 0, f'{name}: state-1 head should be block 0'

    # state-2: block 5000 written and put at head of inactive
    assert len(states[2][0]) == 0 and len(states[2][1]) == 8, f'{name}: state-2 counts'
    assert [b for _, _, _, b in states[2][1][:2]] == [5000, 0], f'{name}: state-2 order {states[2][1]}'

    # state-3: flushed then re-read 5000 -> only 1 non-null page (for 5000)
    assert len(states[3][0]) == 0 and len(states[3][1]) == 8, f'{name}: state-3 counts'
    non_null_3 = [b for _, _, p, b in states[3][1] if p != '0x0000000000000000']
    assert non_null_3 == [5000], f'{name}: state-3 non_null={non_null_3}'

    # state-4: active has [5000, 5003, 5007, 5002, 5004] with ref=1
    assert [b for _, _, _, b in states[4][0]] == [5000, 5003, 5007, 5002, 5004], f'{name}: state-4 active {states[4][0]}'
    assert len(states[4][1]) == 3, f'{name}: state-4 inactive'

    # state-5: put 5007, 5000, 5004 -> active=[5003, 5002], inactive head=[5004, 5000, 5007]
    assert [b for _, _, _, b in states[5][0]] == [5003, 5002], f'{name}: state-5 active {states[5][0]}'
    assert [b for _, _, _, b in states[5][1][:3]] == [5004, 5000, 5007], f'{name}: state-5 inactive {states[5][1]}'

    # state-6: flushed 3 pages from inactive tail -> only 2 active buffers remain non-null in whole cache
    assert [b for _, _, _, b in states[6][0]] == [5003, 5002], f'{name}: state-6 active'
    non_null_6 = [b for _, _, p, b in states[6][1] if p != '0x0000000000000000']
    assert non_null_6 == [], f'{name}: state-6 expected all inactive freed, got {non_null_6}'


def main():
    for harts in (1, 2):
        # test-1: superblock
        name = f'hart{harts}-case1'
        t = build(name, LAB7_TEST=1, SCENARIO=1, CPUNUM=harts)
        out = run_qemu(name, t, harts, b'hello, world!')
        check_superblock(out, name)
        print(f'{name}: PASS', flush=True)

        # test-2: bitmap
        name = f'hart{harts}-case2'
        t = build(name, LAB7_TEST=1, SCENARIO=2, CPUNUM=harts)
        out = run_qemu(name, t, harts, b'lab-7 test-2 DONE')
        check_bitmap(out, name)
        print(f'{name}: PASS', flush=True)

        # test-3: buffer LRU
        name = f'hart{harts}-case3'
        t = build(name, LAB7_TEST=1, SCENARIO=3, CPUNUM=harts)
        out = run_qemu(name, t, harts, b'lab-7 test-3 DONE')
        check_buffer(out, name)
        print(f'{name}: PASS', flush=True)

    # Production build + smoke test
    name = 'production-hart2'
    t = build(name, CPUNUM=2)
    out = run_qemu(name, t, 2, b'hello, world!')
    check_superblock(out, name)
    print(f'{name}: PASS', flush=True)

    print('ALL LAB 7 TESTS PASSED')


if __name__ == '__main__':
    main()
