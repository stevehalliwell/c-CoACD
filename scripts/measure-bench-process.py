#!/usr/bin/env python3
"""Run one native Windows coacd-bench process; emit its CPU and peak bytes as JSON.

Forward bench output to new files. Report counters for the entire process,
including qualification and quality checks; cold wall samples are in stdout TSV.
"""
import argparse
import ctypes as ct
from ctypes import wintypes as w
import json
from pathlib import Path
import subprocess
import sys


class Memory(ct.Structure):
    _fields_ = [('cb', w.DWORD), ('page_faults', w.DWORD)] + [
        (name, ct.c_size_t) for name in (
            'peak_working_set', 'working_set', 'peak_paged_pool', 'paged_pool',
            'peak_nonpaged_pool', 'nonpaged_pool', 'private_commit', 'peak_private_commit')]


def counters(process):
    # Popen holds the Windows process handle open after wait(); PID lookup would race exit.
    handle = int(process._handle)
    times = [w.FILETIME() for _ in range(4)]
    get_times = ct.WinDLL('kernel32', use_last_error=True).GetProcessTimes
    get_times.argtypes = [w.HANDLE, *([ct.POINTER(w.FILETIME)] * 4)]
    if not get_times(handle, *(ct.byref(t) for t in times)):
        raise ct.WinError(ct.get_last_error())
    memory = Memory()
    memory.cb = ct.sizeof(memory)
    get_memory = ct.WinDLL('psapi', use_last_error=True).GetProcessMemoryInfo
    get_memory.argtypes = [w.HANDLE, ct.POINTER(Memory), w.DWORD]
    if not get_memory(handle, ct.byref(memory), memory.cb):
        raise ct.WinError(ct.get_last_error())

    def millis(t):
        return ((t.dwHighDateTime << 32) | t.dwLowDateTime) / 10_000

    return {'process_user_ms': millis(times[3]), 'process_kernel_ms': millis(times[2]),
            'process_peak_working_set_bytes': memory.peak_working_set,
            'process_peak_private_commit_bytes': memory.peak_private_commit}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, required=True, help='new file prefix for .tsv and .log')
    parser.add_argument('--timeout', type=int, default=180, help='seconds per process (default: 180)')
    parser.add_argument('command', nargs=argparse.REMAINDER, help='-- BENCH.exe [arguments]')
    args = parser.parse_args()
    command = args.command[1:] if args.command[:1] == ['--'] else args.command
    if not command or args.timeout <= 0:
        parser.error('provide a benchmark executable and a positive timeout')
    if sys.platform != 'win32':
        parser.error('process counters require native Windows Python')
    try:
        with open(str(args.out) + '.tsv', 'xb') as out, open(str(args.out) + '.log', 'xb') as log:
            with subprocess.Popen(command, stdout=out, stderr=log) as process:
                try:
                    process.wait(timeout=args.timeout)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait()
                    print(json.dumps({'error': {'code': 'timeout', 'message': 'benchmark timed out'}}))
                    return 1
                print(json.dumps({'exit': process.returncode, **counters(process)}))
                return 0 if process.returncode == 0 else 1
    except OSError as exc:
        print(json.dumps({'error': {'code': 'os_error', 'message': str(exc)}}))
        return 1


if __name__ == '__main__':
    sys.exit(main())
