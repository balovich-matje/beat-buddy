"""Replay local audio silently and sample the actual Qt overlay process."""
import argparse
import json
from pathlib import Path
import re
import statistics
import subprocess
import sys
import tempfile
import time

def gpu():
    # Includes the compositor and other apps. Do not attribute this to BeatBuddy.
    if sys.platform == 'darwin':
        info = subprocess.check_output(['ioreg', '-r', '-c', 'IOAccelerator', '-d', '1'])
        match = re.search(rb'"Device Utilization %"=(\d+)', info)
        if match:
            return int(match[1])

def main():
    import psutil
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('exe', type=Path)
    cli.add_argument('pack', type=Path)
    cli.add_argument('song', type=Path)
    cli.add_argument('--seconds', type=int, choices=range(6,31), default=12)
    cli.add_argument('--start', type=float, default=30)
    cli.add_argument('--counts', type=int, nargs='+', default=[1,3,6])
    cli.add_argument('--budget', type=int, choices=[0,1,2], default=0)
    args = cli.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        pcm = Path(tmp)/'in.raw'
        subprocess.run(['ffmpeg','-nostdin','-v','error','-ss',str(args.start),'-i',args.song,
                        '-t',str(args.seconds),'-vn','-ar','48000','-ac','1','-f','f32le',pcm],check=True)
        if pcm.stat().st_size < args.seconds*192000 - 7680:
            cli.error('Track is too short')
        for i,count in enumerate(args.counts):
            folder = Path(tmp)/str(i)
            command = [str(args.exe.resolve()), '--bench-qa', str(args.pack), str(pcm),
                       str(folder), '1', str(count), str(args.budget)]
            cpu, rss, usage, rates = [], [], [], []
            with subprocess.Popen(command) as child:
                proc = psutil.Process(child.pid)
                deadline = time.monotonic()+args.seconds+30
                try:
                    while not folder.exists() and child.poll() is None and time.monotonic()<deadline:
                        time.sleep(.1)
                    time.sleep(2)
                    proc.cpu_percent()
                    while child.poll() is None:
                        if time.monotonic()>deadline:
                            raise TimeoutError(command)
                        time.sleep(.5)
                        if child.poll() is not None:
                            break
                        cpu.append(proc.cpu_percent())
                        rss.append(proc.memory_info().rss)
                        value = gpu()
                        if value is not None:
                            usage.append(value)
                        if sys.platform.startswith('linux'):
                            for path in Path('/sys/class/power_supply').glob('BAT*/power_now'):
                                if (path.parent/'status').read_text().strip() == 'Discharging':
                                    rates.append(int(path.read_text())/1e6)
                except psutil.NoSuchProcess:
                    pass
                finally:
                    if child.poll() is None:
                        child.kill()
                if child.wait() or not cpu or not rss:
                    raise RuntimeError(command)
            row = json.loads((folder/'stats.json').read_text())
            row.update(cpu_pct_one_core=round(statistics.median(cpu),1),
                       peak_sampled_mib=round(max(rss)/2**20,1),
                       ticks_per_second=round(row['ticks']*1000/row['elapsedMs'],1),
                       system_gpu_pct=statistics.median(usage) if usage else None,
                       battery_watts=statistics.median(rates) if rates else None)
            print(json.dumps(row), flush=True)

if __name__ == '__main__':
    main()
