"""Isolated TCP regression probe; uses a separate executable copy and save folder."""
import argparse, ctypes, hashlib, json, os, shutil, socket, subprocess, time
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
class Probe:
    def __init__(self,name,aspect='32:9',window=False):
        self.folder=ROOT/'logs'/name;self.folder.mkdir(parents=True,exist_ok=True)
        (self.folder/'logs').mkdir(exist_ok=True)
        self.exe=self.folder/'Megaman_Xtreme_2.exe'
        shutil.copy2(ROOT/'generated_adaptive/build/Megaman_Xtreme_2.exe',self.exe)
        (self.folder/'rom.cfg').write_text(str(next((ROOT/'roms').glob('*.gbc'))))
        port_socket=socket.socket();port_socket.bind(('127.0.0.1',0));port=port_socket.getsockname()[1];port_socket.close()
        env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH']
        env.update(MMX2_WIDESCREEN=aspect,GBRECOMP_DEBUG_PORT=str(port),GBRECOMP_NO_LAUNCHER='1')
        env['MMX2_INTERPOLATE']='0'
        env.pop('MMX2_ADAPTIVE_DUMP',None);env.pop('MMX2_ADAPTIVE_TRACE',None)
        route='60:S:2,180:S:2,300:A:2,420:A:2,540:S:2,660:A:2,'+','.join(f'{f}:A:2' for f in range(980,4381,40))
        args=[str(self.exe),'--input',route,'--log-file','logs/run.log']
        if not window:args+=['--benchmark']
        self.output=open(self.folder/'process.log','wb')
        self.process=subprocess.Popen(args,cwd=self.folder,env=env,stdout=self.output,stderr=subprocess.STDOUT,creationflags=subprocess.CREATE_NO_WINDOW)
        until=time.monotonic()+20
        while True:
            try:self.sock=socket.create_connection(('127.0.0.1',port),timeout=1);break
            except OSError:
                if self.process.poll() is not None or time.monotonic()>until:raise RuntimeError('probe did not start')
                time.sleep(.05)
        self.sock.settimeout(40);self.reader=self.sock.makefile('r',encoding='utf8');self.id=0;self.pending=''
        self.command('pause')
    def line(self):
        line=self.pending or self.reader.readline();self.pending=''
        if not line:raise RuntimeError('debug socket closed')
        result,end=json.JSONDecoder().raw_decode(line)
        self.pending=line[end:].strip()
        return result
    def command(self,cmd,**kwargs):
        self.id+=1;self.sock.sendall((json.dumps(dict(cmd=cmd,id=self.id,**kwargs))+'\n').encode())
        while True:
            r=self.line()
            if r.get('id')==self.id:
                if 'error' in r:raise RuntimeError(r)
                return r
    def event(self,event):
        while True:
            r=self.line()
            if r.get('event')==event:return r
    def run_to(self,frame):
        self.command('run_to_frame',frame=frame);self.event('run_to_done')
    def step(self,n):
        self.command('step',count=n);self.event('step_done')
    def buttons(self,mask):self.command('mmx2_buttons',buttons=mask)
    def capture(self,name,**kwargs):
        assert self.command('mmx2_capture',**kwargs)['ok']
        shutil.copy2(self.folder/'logs/probe.ppm',self.folder/(name+'.ppm'))
        return self.command('mmx2_view')
    def ram(self,addr,n):return bytes.fromhex(self.command('read_ram',addr=f'{addr:04x}',len=n)['hex'])
    def close(self):
        try:self.command('quit')
        except (OSError,RuntimeError):pass
        self.process.wait(timeout=10);self.reader.close();self.sock.close();self.output.close()

def main():
    results={}
    p=Probe('adaptive-probe')
    try:
        p.run_to(4400)
        results['stage_entry']=p.capture('entry-32x9')
        assert results['stage_entry']['width']==512
        assert results['stage_entry']['left']==0
        assert results['stage_entry']['scans']>0
        assert p.ram(0xce01,1)[0]&0x80,'first enemy must be loaded outside native screen'
        for width in (256,336,512,768,1024,160):
            p.command('mmx2_width',width=width);p.step(4)
            state=p.capture(f'width-{width}');results[f'width-{width}']=state
            assert state['width']==width
            assert state['valid']==1,'gameplay unexpectedly fell back to native UI'
            lo,hi=state['bounds']
            if hi-lo>=width:assert lo<=state['left']<=hi-width
            else:assert abs((lo-state['left'])-(state['left']+width-hi))<=1
        p.command('mmx2_width',width=512);p.step(4)
        assert p.command('mmx2_save')['ok']
        original=(p.folder/'logs/probe.state').read_bytes()
        p.step(30);first=p.capture('after-save-replay-a');ram_a=p.ram(0xc100,256)+p.ram(0xca00,256)+p.ram(0xce00,256)
        assert p.command('mmx2_load')['ok'];p.step(30)
        second=p.capture('after-save-replay-b');ram_b=p.ram(0xc100,256)+p.ram(0xca00,256)+p.ram(0xce00,256)
        results['save_replay_ram_equal']=ram_a==ram_b
        results['save_replay_pixels_equal']=(p.folder/'after-save-replay-a.ppm').read_bytes()==(p.folder/'after-save-replay-b.ppm').read_bytes()
        assert results['save_replay_ram_equal']
        assert results['save_replay_pixels_equal']
    finally:p.close()
    (ROOT/'logs/adaptive-probe-results.json').write_text(json.dumps(results,indent=2))
    print(json.dumps(results,indent=2))
if __name__=='__main__':main()
