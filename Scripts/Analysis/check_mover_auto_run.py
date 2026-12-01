"""Check an automatic A/B/C run's coverage; no claim of mitigation effectiveness."""
import argparse
import csv
import math
from pathlib import Path


def read(path):
    with path.open(encoding='utf-8-sig', newline='') as f:
        return list(csv.DictReader(f))


def check(folder):
    events = read(folder / 'auto_events.csv')
    samples = read(folder / 'samples.csv')
    read(folder / 'mover_rollbacks.csv')  # zero event rows is valid
    clean = bool(events) and events[0].get("detail") == "ABC_20s_clean"
    problems = []
    def require(ok, msg):
        if not ok:
            problems.append(msg)
    require(bool(events) and events[0]['event'] == 'run_start' and events[-1]['event'] == 'run_complete', 'Missing completed run marker')
    require([int(e['trial_mode']) for e in events if e['event']=='trial_start']==[1,2,3], 'Wrong trial start order')
    require([int(e['trial_mode']) for e in events if e['event']=='trial_complete']==[1,2,3], 'Missing completed trials')
    require(not any(e['event']=='run_abort' for e in events), 'Aborted run')
    for m in (1,2,3):
        es = [e for e in events if int(e['trial_mode'])==m]
        rows = [r for r in samples if int(r['mode'])==m]
        prefix = f'Mode {m}: '
        starts = [float(e['trial_time_s']) for e in es if e['event']=='burst_start']
        ends = [float(e['trial_time_s']) for e in es if e['event']=='burst_end']
        require(len(starts)==len(ends)==(0 if clean else 3), prefix+'missing burst transitions')
        require(clean or (len(starts)==3 and all(0<=a-b<=.25 for a,b in zip(starts,(6.5,11.5,16.5)))), prefix+'burst schedule missed')
        require(clean or (len(starts)==len(ends)==3 and all(1.15<=b-a<=1.5 for a,b in zip(starts,ends))), prefix+'burst duration out of tolerance')
        keys = [e['detail'] for e in es if e['event']=='input']
        require(keys==['W','S','release']*4, prefix+'input sequence incomplete')
        if not rows:
            problems.append(prefix+'no samples'); continue
        times = [float(r['auto_trial_s']) for r in rows]
        require(times[0]<=.5 and times[-1]>=19.5, prefix+'sample coverage incomplete')
        require(all(0<b-a<=.5 for a,b in zip(times,times[1:])), prefix+'sample gap or nonmonotonic times')
        require(len({r['segment'] for r in rows})==1, prefix+'unexpected segment split')
        require({r['auto_input'] for r in rows}=={'W','S','REST'}, prefix+'missing input phase samples')
        if clean:
            require(all(r['burst_active']=='0' and int(r['burst_count'])==0 for r in rows), prefix+'unexpected burst in clean run')
        else:
            require(all(any(r['burst_active']=='1' and int(r['burst_count'])==n for r in rows) for n in (1,2,3)), prefix+'missing active burst samples')
        for col in ('visual_offset_cm','server_now_gap_cm','reported_speed_xy'):
            require(any(r[col]!='NA' and math.isfinite(float(r[col])) for r in rows), prefix+f'{col} unavailable')
    return problems


if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path, help='One GUID folder under LocalRubberbandCompareAuto')
    args=parser.parse_args()
    try:
        issues=check(args.folder)
    except (OSError, ValueError, KeyError, TypeError) as e:
        issues=[str(e)]
    if issues:
        print('CHECK FAILED / review required:')
        print('\n'.join('- '+x for x in issues))
        raise SystemExit(1)
    print('Coverage check PASS (not a mitigation or statistical test).')
