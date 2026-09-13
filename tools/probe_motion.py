"""Check presentation cadence, interpolation, and identical guest simulation."""
import json,shutil,time
from probe_adaptive import Probe,ROOT

def main():
    p=Probe('adaptive-motion',window=True);results={}
    try:
        shutil.copy2(ROOT/'logs/adaptive-probe/logs/probe.state',p.folder/'logs/probe.state')
        assert p.command('mmx2_load')['ok'];p.step(4)
        p.buttons(1)
        p.step(16)
        p.command('mmx2_save')
        p.step(30)
        plain=b''.join(p.ram(a,256) for a in range(0xc000,0xd000,256))
        assert p.command('mmx2_load')['ok']
        p.buttons(1)
        p.command('mmx2_interpolate',enabled=1);p.step(30)
        smooth=b''.join(p.ram(a,256) for a in range(0xc000,0xd000,256))
        results['simulation_ram_equal']=plain==smooth
        assert plain==smooth,'interpolation changed guest RAM'
        moving=False
        for n in range(12):
            p.step(1)
            before=p.ram(0xc100,256)+p.ram(0xca00,256)
            p.capture('motion-start',phase=0)
            p.capture('motion-mid',phase=.5)
            p.capture('motion-end',phase=1)
            assert before==p.ram(0xc100,256)+p.ram(0xca00,256)
            a=(p.folder/'motion-start.ppm').read_bytes();b=(p.folder/'motion-mid.ppm').read_bytes();c=(p.folder/'motion-end.ppm').read_bytes()
            if a!=b and b!=c:moving=True;break
        results['distinct_intermediate_pose']=moving
        assert moving,'no intermediate motion observed'
        for enabled in (0,1):
            p.command('mmx2_interpolate',enabled=enabled)
            p.buttons(0)
            p.step(30)
            start=p.command('mmx2_present_stats');t=time.monotonic()
            p.step(180)
            elapsed=time.monotonic()-t;end=p.command('mmx2_present_stats')
            values={key:end[key]-start[key] for key in ('frames','presents','midpoints')}
            values['seconds']=elapsed;values['guest_hz']=values['frames']/elapsed;values['present_hz']=values['presents']/elapsed
            results['interpolated' if enabled else 'ordinary']=values
        (ROOT/'logs/adaptive-motion-results.json').write_text(json.dumps(results,indent=2));print(json.dumps(results,indent=2),flush=True)
        assert 50<results['interpolated']['guest_hz']<70
        # Midpoints yield to audio recovery and missed presentation deadlines.
        assert results['interpolated']['midpoints']>results['interpolated']['frames']*.25
        assert results['interpolated']['present_hz']>results['ordinary']['present_hz']*1.25
    finally:p.close()
    (ROOT/'logs/adaptive-motion-results.json').write_text(json.dumps(results,indent=2));print(json.dumps(results,indent=2))
if __name__=='__main__':main()
