"""Click the actual recomp-ui Mods controls, Play, and check runtime/persistence."""
import configparser,json,os,shutil,socket,subprocess,time
from probe_adaptive import Probe,ROOT

class LauncherProbe(Probe):
    def __init__(self,script,seed=None):
        self.folder=ROOT/'logs/mods-probe';self.folder.mkdir(parents=True,exist_ok=True)
        (self.folder/'logs').mkdir(exist_ok=True)
        self.exe=self.folder/'Megaman_Xtreme_2.exe'
        shutil.copy2(ROOT/'generated_adaptive/build/Megaman_Xtreme_2.exe',self.exe)
        shutil.copytree(ROOT/'generated_adaptive/build/assets',self.folder/'assets',dirs_exist_ok=True)
        assert (self.folder/'assets/img/boxart.tga').read_bytes()==(ROOT/'recomp/launcher/boxart.tga').read_bytes()
        (self.folder/'rom.cfg').write_text(str(next((ROOT/'roms').glob('*.gbc'))))
        port_socket=socket.socket();port_socket.bind(('127.0.0.1',0));port=port_socket.getsockname()[1];port_socket.close()
        env=os.environ.copy();env['PATH']='C:/msys64/mingw64/bin;'+env['PATH']
        for key in list(env):
            if key.startswith(('MMX2_','LNG_')):env.pop(key)
        env.update(GBRECOMP_NO_LAUNCHER='0',GBRECOMP_LAUNCHER='1',GBRECOMP_DEBUG_PORT=str(port),LNG_SCRIPT=script)
        if seed:env['MMX2_WIDESCREEN']=seed
        self.output=open(self.folder/'process.log','wb')
        startup=subprocess.STARTUPINFO();startup.dwFlags|=subprocess.STARTF_USESHOWWINDOW;startup.wShowWindow=1
        self.process=subprocess.Popen([str(self.exe),'--log-file','logs/run.log'],cwd=self.folder,env=env,
            stdout=self.output,stderr=subprocess.STDOUT,creationflags=subprocess.CREATE_NO_WINDOW,startupinfo=startup)
        until=time.monotonic()+35
        while True:
            try:self.sock=socket.create_connection(('127.0.0.1',port),timeout=1);break
            except OSError:
                if self.process.poll() is not None or time.monotonic()>until:
                    self.process.terminate();self.process.wait(timeout=10);self.output.close()
                    raise RuntimeError('Mods script did not reach Play; inspect logs/mods-probe')
                time.sleep(.05)
        self.sock.settimeout(40);self.reader=self.sock.makefile('r',encoding='utf8');self.id=0;self.pending=''
        self.command('pause');self.step(4)

def main():
    folder=ROOT/'logs/mods-probe';folder.mkdir(parents=True,exist_ok=True)
    (folder/'mmx2-mods.ini').write_text('[Mods]\nAdaptiveWidescreen=0\nWidth=-1\nInterpolation=0\n')
    prefix='size:1280x800;wait:12;'
    mods='click:1200,48;wait:12;'
    play='click:1150,740;wait:20'
    scripts=[
        ('enabled',prefix+'shot:dashboard.png;'+mods+'shot:disabled.png;click:64,304;wait:5;click:750,424;wait:5;shot:aspects.png;click:670,553;wait:5;click:410,466;wait:5;shot:enabled-32.png;'+play,1,512,1,None),
        ('remembered',prefix+mods+'shot:remembered.png;'+play,1,512,1,None),
        # Even an explicit launch preset must yield to an unchecked UI checkbox.
        ('disabled',prefix+mods+'click:64,304;wait:5;shot:unchecked.png;'+play,0,160,0,'32:9'),
        ('disabled_remembered',prefix+mods+'shot:unchecked-remembered.png;'+play,0,160,0,None),
    ]
    results={}
    for name,script,enabled,width,interpolation,seed in scripts:
        p=LauncherProbe(script,seed)
        try:
            state=p.command('mmx2_mod_state');results[name]=state
            assert (state['enabled'],state['width'],state['interpolation'])==(enabled,width,interpolation),state
            saved=configparser.ConfigParser();saved.read(folder/'mmx2-mods.ini')
            assert saved['Mods'].getint('AdaptiveWidescreen')==enabled
            assert saved['Mods'].getint('Width')==512
            assert saved['Mods'].getint('Interpolation')==1
        finally:p.close()
    for name in ('dashboard','disabled','aspects','enabled-32','remembered','unchecked','unchecked-remembered'):
        data=(folder/(name+'.png')).read_bytes()
        assert data.startswith(b'\x89PNG\r\n\x1a\n') and len(data)>10000,'missing/blank UI capture: '+name
    (ROOT/'logs/mods-probe-results.json').write_text(json.dumps(results,indent=2))
    print(json.dumps(results,indent=2))
if __name__=='__main__':main()
