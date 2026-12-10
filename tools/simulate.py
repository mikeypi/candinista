#!/usr/bin/env python3
"""Configuration-driven SocketCAN dashboard simulator (virtual CAN only)."""
import argparse
import datetime as dt
import math
import socket
import struct
import subprocess
import time
from collections import defaultdict
from pathlib import Path

import yaml


def encode(s, value):
    # Candinista interpolates first, then applies scale and offset.
    scale = s.get('scale', 1)
    if not scale:
        raise ValueError('zero scale: ' + s['register'])
    raw = (value - s.get('offset', 0)) / scale
    if s.get('x_values'):
        pairs = sorted(zip(s['y_values'], s['x_values']))
        raw = max(pairs[0][0], min(pairs[-1][0], raw))
        for (a, x), (b, y) in zip(pairs, pairs[1:]):
            if a <= raw <= b and b > a:
                raw = x + (y-x)*(raw-a)/(b-a)
                break
    width = s['can_data_width']
    signed = s.get('signed', False)
    bits = 8*width
    n = max(-(1 << (bits-1)) if signed else 0,
            min((1 << (bits-int(signed)))-1, round(raw)))
    mask = s.get('mask', 0) or (1 << bits)-1
    return (n & mask).to_bytes(width, 'little' if s.get('little_endian') else 'big')


def groups(sensors):
    by_id = defaultdict(list)
    for s in sensors:
        by_id[s['can_id']].append(s)
    for ident, fields in by_id.items():
        mux = {(s['multiplexer_offset'], s['multiplexer_value']) for s in fields if s.get('multiplexed')}
        for key in sorted(mux) if mux else [None]:
            yield ident, key, [s for s in fields if not s.get('multiplexed') or (s['multiplexer_offset'], s['multiplexer_value']) == key]


def frames(grouped, values, scenario, t):
    for ident, mux, fields in grouped:
        if scenario == 'timeouts' and 45 <= t < 65 and any(s['register'] in ('GPS_SPEED', 'WATER_TEMP', 'TPMS_RR_PRESSURE') for s in fields):
            continue
        data = bytearray(8)
        if mux:
            data[mux[0]] = mux[1]
        for s in fields:
            name = s['register']
            if name not in values:
                raise ValueError('No simulation model for ' + name)
            off = s['can_data_offset']
            encoded = encode(s, values[name])
            if off < 0 or off+len(encoded)>8:
                raise ValueError('Invalid field: '+name)
            for i, b in enumerate(encoded):
                data[off+i] |= b
        yield ident, bytes(data)


def motion(t, performance):
    points = [(0,0),(10,0),(20,30),(30,60),(50,60),(60,35),(70,35),(80,55),(90,55),(100,20),(110,0),(120,0)]
    if performance:
        points = [(0,0),(10,0),(14,60),(35,60),(39,20),(55,20),(60,70),(85,70),(90,0),(120,0)]
    for (a,u),(b,v) in zip(points, points[1:]):
        if a <= t < b:
            return (u+(v-u)*(t-a)/(b-a))*.44704, (v-u)*.44704/(b-a)
    return 0,0


def values_at(t, elapsed, scenario, lat, lon, now):
    v, accel = motion(t, scenario == 'performance')
    rate = 6 if 35 <= t < 50 else -5 if 65 <= t < 80 else 0
    heading = (350+6*min(max(t-35,0),15)-5*min(max(t-65,0),15))%360
    warm = min(elapsed/100,1)
    fix = not 92 <= t < 97
    warning = scenario == 'warnings' and 35 <= t < 85
    sweep = (1-math.cos(t*math.tau/120))/2
    d = dict(GPS_LAT=lat, GPS_LON=lon, GPS_SPEED=v*3.6,
             GPS_ALT=56+15*math.sin(t*math.pi/120), GPS_SAT_COUNT=12 if fix else 0,
             GPS_STATUS=4 if fix else 1, GPS_HEADING_MOTION=heading,
             GPS_VEHICLE_MOTION=heading, GPS_ACCEL_X=accel/9.80665,
             GPS_ACCEL_Y=v*math.radians(rate)/9.80665, GPS_ACCEL_Z=-1+.02*math.sin(t*8),
             WATER_TEMP=115 if warning else 18+70*warm,
             OIL_TEMP=18+67*warm, INTAKE_TEMP=25+12*max(0,accel)-.2*v,
             OIL_PRESSURE=.2 if warning else 1.2+min(v/8,3),
             MAP=max(.25,min(2.5, .85+.65*accel)))
    for part in ('year','month','day','hour','minute','second'):
        d['GPS_UTC_'+part.upper()] = getattr(now,part)
    for i, tire in enumerate(('FL','FR','RL','RR')):
        prefix='TPMS_'+tire+'_'
        d.update({prefix+'PRESSURE': (18 if warning and i==3 else 32+i*.4+3*warm)/14.503773773,
                  prefix+'TEMP': 22+i+18*warm, prefix+'BATTERY': 2.1 if warning and i==0 else 3.0,
                  prefix+'LEAK': int(warning and i==3)})
    if scenario == 'sweep':
        d.update(WATER_TEMP=130*sweep, OIL_TEMP=100*sweep, INTAKE_TEMP=130*sweep,
                 OIL_PRESSURE=8*sweep, MAP=1+3*sweep)
    return d,v,heading


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--config',type=Path,default=Path(__file__).resolve().parent.parent/'config.yaml')
    p.add_argument('--interface',default='vcan0')
    p.add_argument('--scenario',choices=['normal','performance','warnings','timeouts','sweep'],default='normal')
    p.add_argument('--dry-run',action='store_true')
    p.add_argument('--cycles',type=int,default=0,help='number of 120-second cycles; default unlimited (one for dry-run)')
    a=p.parse_args()
    grouped=list(groups(yaml.safe_load(a.config.read_text())['sensors']))
    sock=None
    if not a.dry_run:
        # Verify actual interface type, not merely its name.
        import json
        info=json.loads(subprocess.check_output(['ip','-j','-d','link','show','dev',a.interface]))
        if not info or info[0].get('linkinfo',{}).get('info_kind')!='vcan':
            p.error('interface must be virtual CAN (vcan)')
        sock=socket.socket(socket.AF_CAN,socket.SOCK_RAW,socket.CAN_RAW)
        sock.bind((a.interface,))
    lat,lon=37.5,-122.3
    start=time.monotonic()
    now=dt.datetime.now(dt.timezone.utc)
    limit=(a.cycles or (1 if a.dry_run else 0))*1200
    i=0
    try:
        while not limit or i<limit:
            elapsed=i*.1
            t=elapsed%120
            d,v,heading=values_at(t,elapsed,a.scenario,lat,lon,now+dt.timedelta(seconds=elapsed))
            for ident,data in frames(grouped,d,a.scenario,t):
                if sock:
                    can_id=ident | (0x80000000 if ident>0x7ff else 0)
                    sock.send(struct.pack('=IB3x8s',can_id,8,data))
                else:
                    print(f'{t:5.1f} {ident:08X}#{data.hex().upper()}')
            lat+=v*.1*math.cos(math.radians(heading))/111320
            lon+=v*.1*math.sin(math.radians(heading))/(111320*math.cos(math.radians(lat)))
            i+=1
            if sock: time.sleep(max(0,start+i*.1-time.monotonic()))
    except KeyboardInterrupt:
        pass
    finally:
        if sock: sock.close()


if __name__=='__main__': main()
