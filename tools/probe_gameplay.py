"""Exercise native controls, camera scrolling, pause, and intro-room anchoring."""
import json,shutil
from probe_adaptive import Probe,ROOT

def main():
    p=Probe('adaptive-gameplay');results=[]
    try:
        shutil.copy2(ROOT/'logs/adaptive-probe/logs/probe.state',p.folder/'logs/probe.state')
        assert p.command('mmx2_load')['ok'];p.step(4)
        p.buttons(0x80);p.step(2);p.buttons(0);p.step(60)
        results.append(p.capture('menu-pause'))
        assert results[-1]['valid']==0,'pause must use native UI, not stage tiles'
        p.buttons(0x80);p.step(2);p.buttons(0);p.step(60)
        results.append(p.capture('menu-unpause'))
        assert results[-1]['valid']==1,'world renderer did not recover after pause'
        for n in range(30):
            # Move right, repeatedly jump and fire; use actual guest input.
            p.buttons(0x31);p.step(12)
            p.buttons(1);p.step(18)
            if n%3==0:results.append(p.capture(f'route-{n:02}'))
        p.buttons(0);p.step(60)
        results.append(p.capture('room-end'))
        assert any(v['camera_x']>160 for v in results),'camera never scrolled'
        assert any(v['bounds'][0]>0 for v in results),'room lock not reached'
        for _ in range(40):
            p.buttons(0x10);p.step(2)
            p.buttons(0);p.step(28)
        results.append(p.capture('after-dialogue'))
        p.buttons(0x80);p.step(2)
        p.buttons(0);p.step(60)
        results.append(p.capture('pause'))
        p.buttons(0x80);p.step(2)
        p.buttons(0);p.step(60)
        results.append(p.capture('unpause'))
    finally:p.close()
    (ROOT/'logs/adaptive-gameplay-results.json').write_text(json.dumps(results,indent=2));print(json.dumps(results,indent=2))
if __name__=='__main__':main()
