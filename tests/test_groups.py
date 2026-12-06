#!/usr/bin/env python3
"""Group management and scheduling smoke check; no benchmark."""
import subprocess
import test_lab5 as lab5


def main():
    for audit, success in [(1, 1), (1, 0), (0, 1)]:
        name = f'groups-smoke-audit{audit}' + ('-filtered' if not success else '')
        target = lab5.build(name, AEGIS=1, PROC_LIFECYCLE=1, PROC_PREEMPT=1,
                            AGENT_SCHED=1, GROUP_TEST=1, AEGIS_AUDIT=audit,
                            AEGIS_AUDIT_SUCCESS=success)
        lab5.run(name, target, [b'groups USER PASS', b'aegis group cleanup PASS',
                  b'aegis process lifecycle cleaned up'],
                  continued_after=b'aegis process lifecycle cleaned up')
    # 同目录依次退出测试、组调度、生命周期，验证课程镜像不残留扩展入口。
    modes = [
        dict(AEGIS=1, PROC_LIFECYCLE=1, PROC_PREEMPT=1, AGENT_SCHED=1, GROUP_TEST=1),
        dict(AEGIS=1, PROC_LIFECYCLE=1, PROC_PREEMPT=1, AGENT_SCHED=1),
        dict(AEGIS=1, PROC_LIFECYCLE=1, PROC_PREEMPT=1),
        dict(),
    ]
    for index, options in enumerate(modes):
        target = lab5.build('groups-toggle', **options)
        symbols = lab5.symbols(target / 'kernel/kernel-qemu.elf')
        assert ('proc_agentctl' in symbols) == (index < 2)
        assert ('proc_timer_tick' in symbols) == (index < 3)
        assert ('proc_fork' in symbols) == (index < 3)
        assert 'pmem_test_fail_after' not in symbols
        if index:
            lab5.run(f'groups-toggle-{index}', target, [b'lab-5 demo PASS', b'ticks = 3'])
    for flags in [['AGENT_SCHED=1'], ['GROUP_TEST=1'], ['AGENT_SCHED=2'],
                  ['AGENT_SCHED='], ['GROUP_TEST=2'], ['GROUP_TEST='],
                  ['AEGIS=1', 'PROC_LIFECYCLE=1', 'AGENT_SCHED=1'],
                  ['AEGIS=1', 'PROC_LIFECYCLE=1', 'PROC_PREEMPT=1', 'AGENT_SCHED=1',
                   'GROUP_TEST=1', 'PROC_TEST=1']]:
        result = subprocess.run(['make', '--no-print-directory', 'build', *flags], cwd=lab5.ROOT,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        assert result.returncode, flags
    print('Group management smoke check: PASS', flush=True)


if __name__ == '__main__':
    main()
