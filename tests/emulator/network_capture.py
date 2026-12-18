"""Count UDP datagrams from a soak's relay to the private PCSX2 host sockets."""
import argparse
import collections
import ctypes as c
import ipaddress
import json
import os
from pathlib import Path
import struct
import time


class Filter(c.Structure):
    _fields_ = [('length', c.c_uint), ('instructions', c.c_void_p)]


class Header(c.Structure):
    _fields_ = [('seconds', c.c_long), ('micros', c.c_long),
                ('captured', c.c_uint), ('length', c.c_uint)]


class Stats(c.Structure):
    _fields_ = [(name, c.c_uint) for name in ('received', 'dropped', 'ifdrop', 'captured', 'sent', 'netdrop')]


def api():
    folder = Path(os.environ['SystemRoot']) / 'System32' / 'Npcap'
    with os.add_dll_directory(folder):
        lib = c.CDLL(str(folder / 'wpcap.dll'))
    packet = c.POINTER(c.c_ubyte)
    for name, returns, args in (
        ('open_live', c.c_void_p, [c.c_char_p, c.c_int, c.c_int, c.c_int, c.c_char_p]),
        ('geterr', c.c_char_p, [c.c_void_p]),
        ('datalink', c.c_int, [c.c_void_p]),
        ('setnonblock', c.c_int, [c.c_void_p, c.c_int, c.c_char_p]),
        ('compile', c.c_int, [c.c_void_p, c.POINTER(Filter), c.c_char_p, c.c_int, c.c_uint]),
        ('setfilter', c.c_int, [c.c_void_p, c.POINTER(Filter)]),
        ('freecode', None, [c.POINTER(Filter)]),
        ('next_ex', c.c_int, [c.c_void_p, c.POINTER(c.POINTER(Header)), c.POINTER(packet)]),
        ('stats', c.c_int, [c.c_void_p, c.POINTER(Stats)]),
        ('close', None, [c.c_void_p]),
    ):
        fn = getattr(lib, 'pcap_' + name)
        fn.restype, fn.argtypes = returns, args
    return lib


def count(lib, handle, end):
    if lib.pcap_datalink(handle) != 0:
        raise RuntimeError('Expected DLT_NULL on the Windows loopback adapter')
    header, packet = c.POINTER(Header)(), c.POINTER(c.c_ubyte)()
    bucket = None
    totals = collections.Counter()
    print(json.dumps({'status': 'capturing', 'utc_ms': time.time_ns() // 1000000}), flush=True)
    while time.monotonic() < end:
        result = lib.pcap_next_ex(handle, c.byref(header), c.byref(packet))
        if result < 0:
            raise RuntimeError(lib.pcap_geterr(handle).decode('ascii', 'replace'))
        if not result:
            time.sleep(0.025)
            continue
        data = c.string_at(packet, header.contents.captured)
        if len(data) < 24:
            continue
        udp = 4 + (data[4] & 0x0f) * 4
        if len(data) < udp + 4:
            continue
        target = struct.unpack_from('!H', data, udp + 2)[0]
        seconds = header.contents.seconds
        if bucket is not None and seconds != bucket:
            print(json.dumps({'utc_seconds': bucket, 'incoming': dict(totals)}), flush=True)
            totals.clear()
        bucket = seconds
        totals[target] += 1
    if bucket is not None:
        print(json.dumps({'utc_seconds': bucket, 'incoming': dict(totals)}), flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('config', type=Path)
    parser.add_argument('seconds', type=float)
    args = parser.parse_args()
    config = dict(line.split('=', 1) for line in args.config.read_text().splitlines() if '=' in line)
    address = ipaddress.IPv4Address(config['server'])
    port = int(config['port'])
    if not address.is_private or not 1 <= port <= 65535 or args.seconds <= 0:
        parser.error('Expected a private relay address, valid port and positive duration')

    lib = api()
    error = c.create_string_buffer(256)
    handle = lib.pcap_open_live(b'\\Device\\NPF_Loopback', 72, 0, 200, error)
    if not handle:
        raise RuntimeError(error.value.decode('ascii', 'replace'))
    try:
        if lib.pcap_setnonblock(handle, 1, error):
            raise RuntimeError(error.value.decode('ascii', 'replace'))
        program = Filter()
        expression = f'ip and udp and src host {address} and dst host {address} and src port {port}'
        if lib.pcap_compile(handle, c.byref(program), expression.encode('ascii'), 1, 0xffffffff):
            raise RuntimeError(lib.pcap_geterr(handle).decode('ascii', 'replace'))
        try:
            if lib.pcap_setfilter(handle, c.byref(program)):
                raise RuntimeError(lib.pcap_geterr(handle).decode('ascii', 'replace'))
        finally:
            lib.pcap_freecode(c.byref(program))
        count(lib, handle, time.monotonic() + args.seconds)
    finally:
        stats = Stats()
        if lib.pcap_stats(handle, c.byref(stats)) == 0:
            print(json.dumps({'pcap_stats': {name: getattr(stats, name) for name, _ in stats._fields_}}),
                  flush=True)
        lib.pcap_close(handle)


if __name__ == '__main__':
    main()
