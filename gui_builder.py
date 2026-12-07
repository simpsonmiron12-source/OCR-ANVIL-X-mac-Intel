#!/usr/bin/env python3
"""OCR RUPTURE native Windows GUI builder: no third party Python packages."""
from __future__ import annotations
import datetime as dt
import os
import platform
import queue
import shutil
import subprocess
import sys
import threading
import tkinter as tk
from pathlib import Path
from tkinter import ttk, filedialog, messagebox

ROOT = Path(__file__).resolve().parent
VERSION = '0.17.7'
DIST = ROOT / 'dist' / 'Windows' / f'v{VERSION}'
BUILD = ROOT / 'build' / 'Windows' / 'VS2026'

def find_juce() -> str:
    home=Path.home()
    candidates=[]
    for env_name in ('JUCE_DIR','JUCE_ROOT'):
        if os.getenv(env_name): candidates.append(Path(os.environ[env_name]))
    candidates += [ROOT/'JUCE', ROOT.parent/'JUCE',home/'JUCE',home/'Downloads'/'JUCE',Path('C:/JUCE')]
    for parent in (home/'Downloads',home/'Desktop',Path('C:/dev'),Path('C:/Users/Public')):
        if parent.exists():
            try:
                candidates += list(parent.glob('juce*/JUCE'))+list(parent.glob('JUCE*'))
            except OSError: pass
    for c in candidates:
        if (c/'CMakeLists.txt').exists() and (c/'modules'/'juce_core').exists():
            return str(c.resolve())
    return ''

def find_executable(*names: str) -> str:
    for n in names:
        result = shutil.which(n)
        if result: return result
    return ''

def find_inno() -> str:
    candidates=[]
    for x in (os.getenv('ProgramFiles','C:/Program Files'),os.getenv('ProgramFiles(x86)','C:/Program Files (x86)')):
        for v in (7,6): candidates.append(Path(x)/f'Inno Setup {v}'/'ISCC.exe')
    return next((str(x) for x in candidates if x.exists()),'')

def find_vs() -> str:
    candidates=[]
    base=Path(os.getenv('ProgramFiles','C:/Program Files'))/'Microsoft Visual Studio'
    for yr in ('18','2026','2022','17'):
        for edition in ('Community','Professional','Enterprise','BuildTools'):
            candidates.append(base/yr/edition/'Common7'/'Tools'/'VsDevCmd.bat')
    return next((str(p) for p in candidates if p.exists()),'')

def gen_for_vs(vs:str) -> str:
    x=Path(vs).parts
    if '18' in x or '2026' in x: return 'Visual Studio 18 2026'
    return 'Visual Studio 17 2022'

class BuildEngine:
    def __init__(self,log):
        self.log=log
        self.events=[]
    def out(self,message):
        text=str(message).rstrip('\n')
        self.log(text)
        self.events.append(text)
    def run(self,cmd, title, cwd=ROOT):
        self.out(f'\n========== {title} ==========')
        self.out('COMMAND: '+subprocess.list2cmdline(list(map(str,cmd))))
        proc=subprocess.Popen([str(a) for a in cmd],cwd=str(cwd),stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT,text=True,errors='replace',bufsize=1)
        assert proc.stdout is not None
        for line in proc.stdout: self.out(line.rstrip())
        code=proc.wait()
        if code: raise RuntimeError(f'{title} failed, exit {code}; see dist logs')
    def stage_file(self,source:Path,destination:Path) -> Path:
        if not source.is_file():raise RuntimeError(f'Build succeeded but artifact is missing: {source}')
        destination.parent.mkdir(parents=True,exist_ok=True)
        try:
            shutil.copy2(source,destination)
            return destination
        except PermissionError:
            # Do not abort because an older EXE is open in the user's DAW.
            alt=destination.with_name(destination.stem+'_NEW'+destination.suffix)
            shutil.copy2(source,alt)
            self.out('[WARN] Destination EXE is in use; staged new build as '+str(alt))
            return alt
    def stage_bundle(self,source:Path,destination:Path):
        if not source.is_dir():raise RuntimeError(f'VST3 bundle missing: {source}')
        if destination.exists():
            try: shutil.rmtree(destination)
            except PermissionError:
                destination=destination.with_name(destination.stem+'_NEW'+destination.suffix)
                if destination.exists(): shutil.rmtree(destination)
                self.out('[WARN] Existing VST3 is locked, staging as '+str(destination))
        shutil.copytree(source,destination)
        return destination
    def build(self,target,juce,cmake,inno,vs):
        DIST.mkdir(parents=True,exist_ok=True)
        self.out('OCR ANVIL X v'+VERSION+' | '+str(dt.datetime.now()))
        self.out('Project: '+str(ROOT)+'\nOutput: '+str(DIST))
        if platform.system()!='Windows': raise RuntimeError('Windows builder must run on Windows. Use BUILD_MAC.sh on macOS.')
        if not cmake:raise RuntimeError('CMake executable not found. Install CMake and reopen builder.')
        if not juce:raise RuntimeError('JUCE source folder not found. Choose a JUCE 8/9 folder containing modules and CMakeLists.txt.')
        if not vs:raise RuntimeError('Visual Studio C++ tools not found. Install Visual Studio 2026/2022 Desktop development with C++.')
        if target=='installer' and not inno:raise RuntimeError('Inno Setup 6 or 7 is required for installer builds.')
        gen=gen_for_vs(vs)
        self.run([cmake,'-S',str(ROOT),'-B',str(BUILD),'-G',gen,'-A','x64',f'-DJUCE_DIR={juce}'], '1/5 Configure')
        use_vst=target in ('vst3','all','installer')
        use_standalone=target in ('standalone','all','installer')
        if use_vst:self.run([cmake,'--build',str(BUILD),'--config','Release','--target','OcrRupture_VST3','--parallel','8'],'2/5 Compile VST3')
        if use_standalone:self.run([cmake,'--build',str(BUILD),'--config','Release','--target','OcrRupture_Standalone','--parallel','8'],'3/5 Compile Standalone')
        artifacts=BUILD/'OcrRupture_artefacts'/'Release'
        staged_vst=None;staged_exe=None
        if use_vst:
            staged_vst=self.stage_bundle(artifacts/'VST3'/'OCR ANVIL X.vst3',DIST/'VST3'/'OCR ANVIL X.vst3')
            self.out('[OK] VST3: '+str(staged_vst))
        if use_standalone:
            staged_exe=self.stage_file(artifacts/'Standalone'/'OCR ANVIL X.exe',DIST/'Standalone'/'OCR ANVIL X.exe')
            self.out('[OK] EXE: '+str(staged_exe))
        if target=='installer':
            # The Inno compiler sees normal staging names. If locked, copy a
            # verified, newly built source into a private installer stage.
            stage=DIST/'InstallerStaging'
            if stage.exists(): shutil.rmtree(stage)
            stage.mkdir(parents=True)
            shutil.copytree(staged_vst,stage/'VST3'/'OCR ANVIL X.vst3')
            (stage/'Standalone').mkdir()
            shutil.copy2(staged_exe,stage/'Standalone'/'OCR ANVIL X.exe')
            self.run([inno,f'/DDist={stage}',f'/DVersion={VERSION}',str(ROOT/'installer'/'OCR_RUPTURE.iss')], '4/5 Package Installer')
            # ISS writes installer inside stage/Installer; move it to versioned dist.
            official=DIST/'Installer';official.mkdir(exist_ok=True)
            for f in (stage/'Installer').glob('*.exe'):
                self.stage_file(f,official/f.name)
                self.out('[OK] Installer: '+str(official/f.name))
        self.out('5/5 SUCCESS: completed chosen outputs. Location: '+str(DIST))

class Gui(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title('OCR ANVIL X  /  BUILD STUDIO  v'+VERSION)
        self.geometry('1010x720');self.minsize(860,610)
        self.configure(bg='#0c0e14')
        self.messages=queue.Queue()
        self.running=False
        self.juce=tk.StringVar(value=find_juce())
        self.cmake=tk.StringVar(value=find_executable('cmake.exe','cmake'))
        self.inno=tk.StringVar(value=find_inno())
        self.vs=tk.StringVar(value=find_vs())
        self.target=tk.StringVar(value='installer')
        self.status=tk.StringVar(value='Ready. Select an output and press BUILD SELECTED.')
        style=ttk.Style(self);style.theme_use('clam')
        style.configure('TCombobox',fieldbackground='#191e28',background='#191e28',foreground='#f4f5f7')
        style.configure('TProgressbar',background='#f44750',troughcolor='#1c222c')
        header=tk.Frame(self,bg='#171b24',height=76);header.pack(side='top',fill='x')
        tk.Label(header,text='OCR  /  ANVIL X',font=('Segoe UI',23,'bold'),fg='#f1f2f4',bg='#171b24').pack(side='left',padx=20,pady=12)
        tk.Label(header,text='WINDOWS BUILD STUDIO',font=('Segoe UI',10,'bold'),fg='#ec4d58',bg='#171b24').pack(side='right',padx=20)
        actions=tk.Frame(self,bg='#171b24',height=90);actions.pack(side='bottom',fill='x')
        actions.pack_propagate(False)
        self.go=tk.Button(actions,text='BUILD SELECTED',bg='#d73545',fg='white',font=('Segoe UI',12,'bold'),relief='flat',command=self.start)
        self.go.pack(side='left',padx=18,pady=15,ipadx=35,ipady=9)
        self.open=tk.Button(actions,text='OPEN DIST FOLDER',bg='#2b313d',fg='white',relief='flat',command=lambda:os.startfile(DIST) if DIST.exists() else messagebox.showinfo('Not built','Build once first.'))
        self.open.pack(side='left',padx=6,pady=18,ipadx=13,ipady=7)
        self.mac_cloud=tk.Button(actions,text='MAC CLOUD BUILDER',bg='#303b49',fg='white',relief='flat',command=self.open_mac_cloud)
        self.mac_cloud.pack(side='left',padx=6,pady=18,ipadx=8,ipady=7)
        tk.Label(actions,textvariable=self.status,fg='#a9adba',bg='#171b24',wraplength=250,justify='left').pack(side='right',padx=12)
        body=tk.Frame(self,bg='#0c0e14');body.pack(fill='both',expand=True,padx=17,pady=12)
        r=0
        tk.Label(body,text='OUTPUT',fg='#f44750',font=('Segoe UI',10,'bold'),bg='#0c0e14').grid(row=r,column=0,sticky='w',pady=(0,6));r+=1
        options=[('VST3 plugin','vst3'),('Standalone EXE','standalone'),('VST3 + EXE','all'),('VST3 + EXE + Installer','installer')]
        targets=tk.Frame(body,bg='#0c0e14');targets.grid(row=r,column=0,columnspan=3,sticky='w',pady=(0,17));r+=1
        for label,value in options:
            tk.Radiobutton(targets,text=label,value=value,variable=self.target,bg='#0c0e14',fg='#eceff3',selectcolor='#292e39',activebackground='#0c0e14',activeforeground='#f44750').pack(side='left',padx=(0,17))
        tk.Label(body,text='DEPENDENCIES  (auto-detected; editable)',fg='#f44750',font=('Segoe UI',10,'bold'),bg='#0c0e14').grid(row=r,column=0,sticky='w',pady=(0,8));r+=1
        for name,var,is_dir in [('JUCE (8 or 9)',self.juce,True),('CMAKE',self.cmake,False),('VISUAL STUDIO DEVCMD',self.vs,False),('INNO SETUP',self.inno,False)]:
            tk.Label(body,text=name,fg='#a2acbe',bg='#0c0e14').grid(row=r,column=0,sticky='w',pady=4)
            tk.Entry(body,textvariable=var,bg='#1a1e27',fg='#f7f7f7',insertbackground='white',relief='flat',font=('Consolas',9)).grid(row=r,column=1,sticky='ew',padx=(14,8),ipady=5)
            tk.Button(body,text='BROWSE',bg='#2b303b',fg='white',relief='flat',command=lambda v=var,d=is_dir:self.select(v,d)).grid(row=r,column=2,sticky='ew')
            r+=1
        tk.Label(body,text='BUILD OUTPUT',fg='#f44750',font=('Segoe UI',10,'bold'),bg='#0c0e14').grid(row=r,column=0,sticky='w',pady=(20,9));r+=1
        log_frame=tk.Frame(body,bg='#0c0e14');log_frame.grid(row=r,column=0,columnspan=3,sticky='nsew')
        body.grid_rowconfigure(r,weight=1);body.grid_columnconfigure(1,weight=1)
        self.log=tk.Text(log_frame,bg='#10141b',fg='#c9d2df',font=('Consolas',9),insertbackground='white',wrap='word',relief='flat')
        scroll=tk.Scrollbar(log_frame,command=self.log.yview)
        self.log.configure(yscrollcommand=scroll.set)
        scroll.pack(side='right',fill='y');self.log.pack(fill='both',expand=True)
        self.after(80,self.poll)
        self.print_line('OCR ANVIL X v'+VERSION+' initialized. Output: '+str(DIST))
    def open_mac_cloud(self):
        # Launch a separate native window; upload is authorized in that window.
        path = ROOT / 'mac_cloud_builder.py'
        if not path.is_file():
            messagebox.showerror('Missing builder', f'Cloud builder not found: {path}')
            return
        try:
            subprocess.Popen([sys.executable, str(path)], cwd=str(ROOT))
        except OSError as exc:
            messagebox.showerror('Cloud builder launch failed', str(exc))

    def select(self,var,is_dir):
        p=filedialog.askdirectory() if is_dir else filedialog.askopenfilename()
        if p: var.set(p)
    def print_line(self,s):
        self.log.insert('end',str(s)+'\n');self.log.see('end')
    def start(self):
        if self.running:return
        self.running=True;self.go.configure(state='disabled');self.status.set('Building...')
        t=self.target.get();juce=self.juce.get();cmake=self.cmake.get();vs=self.vs.get();inno=self.inno.get()
        def worker():
            engine=BuildEngine(lambda line:self.messages.put(('line',line)))
            try:
                engine.build(t,juce,cmake,inno,vs)
                self.messages.put(('end',True,'Build successful'))
            except Exception as e:
                engine.out('[ERROR] '+repr(e))
                self.messages.put(('end',False,str(e)))
            finally:
                dest=DIST/'logs';dest.mkdir(parents=True,exist_ok=True)
                (dest/'build-gui.log').write_text('\n'.join(engine.events)+'\n',encoding='utf8')
                (dest/'build-compiler.log').write_text('\n'.join(engine.events)+'\n',encoding='utf8')
                (dest/'build-errors.log').write_text('\n'.join(x for x in engine.events if '[ERROR]' in x or 'error C' in x or 'fatal error' in x)+'\n',encoding='utf8')
        threading.Thread(target=worker,daemon=True).start()
    def poll(self):
        try:
            while True:
                kind,*data=self.messages.get_nowait()
                if kind=='line':self.print_line(data[0])
                else:
                    success,msg=data
                    self.running=False;self.go.configure(state='normal');self.status.set(msg)
                    if not success:messagebox.showerror('Build failed',msg)
        except queue.Empty:pass
        self.after(90,self.poll)

def main():
    if len(sys.argv)>1 and sys.argv[1]=='--cli':
        target=sys.argv[2] if len(sys.argv)>2 else 'all'
        t={'all':'all','vst3':'vst3','standalone':'standalone','installer':'installer'}.get(target)
        if not t:raise SystemExit('Target must be vst3, standalone, all, or installer')
        engine=BuildEngine(print)
        try: engine.build(t,find_juce(),find_executable('cmake.exe','cmake'),find_inno(),find_vs())
        except Exception as e: print('ERROR:',e);raise SystemExit(1)
    else: Gui().mainloop()
if __name__=='__main__':main()
