#!/usr/bin/env python3
"""OCR ANVIL X Mac Cloud Build Studio — private GitHub Actions repositories.

Uses a user-installed and authenticated GitHub CLI and Git. Publishing is only
performed after an explicit button/CLI action. No tokens or passwords are read
into the program, saved, or uploaded.
"""
from __future__ import annotations
import argparse
import json
import os
import queue
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import threading
import time
import tkinter as tk
import uuid
from pathlib import Path
from tkinter import ttk, messagebox

ROOT = Path(__file__).resolve().parent
VERSION = '0.17.7'
WORKFLOW = 'mac-cloud.yml'
REPO_DEFAULTS = {'arm64': 'OCR-ANVIL-X-mac-ARM64', 'x86_64': 'OCR-ANVIL-X-mac-Intel'}
ARCH_LABELS = {'arm64': 'Apple Silicon / arm64', 'x86_64': 'Intel / x86_64'}
SOURCE_PATHS = (
    'CMakeLists.txt', 'src', 'Assets', 'tests', 'scripts', 'installer',
    'BUILD_MAC.sh', 'BUILD_WINDOWS.bat', 'BUILD_MAC_CLOUD.bat',
    'START_GUI_BUILDER.bat', 'START_MAC_CLOUD_BUILDER.bat',
    'TEST_DSP.bat', 'gui_builder.py',
    'mac_cloud_builder.py', '.gitignore', '.github/workflows/mac-cloud.yml',
)
REPO_NAME = re.compile(r'^[A-Za-z0-9][A-Za-z0-9._-]{0,99}$')


def command_preview(args: list[str]) -> str:
    return subprocess.list2cmdline(args)


def check_repo_name(name: str) -> str:
    candidate = name.strip()
    if not REPO_NAME.fullmatch(candidate) or candidate.endswith('.git'):
        raise ValueError(f'Invalid repository name {candidate!r}; use letters, numbers, _, - or .')
    return candidate


def artifact_name(arch: str, request_id: str) -> str:
    if arch not in ARCH_LABELS or not re.fullmatch(r'[0-9a-f]{8}', request_id):
        raise ValueError('Invalid architecture or request ID')
    return f'OCR-ANVIL-X-macOS-{arch}-{request_id}'


def matching_run(runs: list[dict], arch: str, request_id: str) -> dict | None:
    needle = f'ANVIL X {arch} / {request_id}'
    return next((r for r in runs if r.get('displayTitle') == needle), None)


def latest_successful(runs: list[dict], arch: str) -> dict | None:
    return next((r for r in runs if r.get('conclusion') == 'success'
                 and re.fullmatch(rf'ANVIL X {re.escape(arch)} / [0-9a-f]{{8}}',
                                  r.get('displayTitle', ''))), None)


def ensure_no_link(source: Path):
    if source.is_symlink():
        raise RuntimeError(f'Refusing to upload symbolic link: {source}')
    if source.is_dir():
        for base, dirs, files in os.walk(source):
            for part in dirs + files:
                if (Path(base) / part).is_symlink():
                    raise RuntimeError(f'Refusing to upload symbolic link: {Path(base) / part}')


def copy_project(destination: Path):
    """Whitelist project code only; never copy build/dist/.git/credentials."""
    for rel in SOURCE_PATHS:
        src = ROOT / rel
        if not src.exists():
            raise RuntimeError(f'Missing project source: {src}')
        ensure_no_link(src)
        dest = destination / rel
        if src.is_dir():
            shutil.copytree(src, dest, dirs_exist_ok=True,
                            ignore=shutil.ignore_patterns('__pycache__', '*.pyc', '*.log', '.DS_Store',
                                                          '.env', '*.p12', '*.p8', '*.pem',
                                                          '*.key', '*.mobileprovision', '.git',
                                                          'build', 'dist'))
        else:
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(src, dest)


class CloudEngine:
    def __init__(self, logger=print, stop: threading.Event | None = None):
        self.logger = logger
        self.stop = stop or threading.Event()
        self.username: str | None = None
        self.logfile = ROOT / 'dist' / 'macOS' / f'v{VERSION}' / 'cloud-builder.log'

    def log(self, message: str):
        self.logger(message)
        try:
            self.logfile.parent.mkdir(parents=True, exist_ok=True)
            with self.logfile.open('a', encoding='utf-8') as file:
                file.write(message + '\n')
        except OSError:
            pass  # Never fail the build just because a log file is locked.

    def execute(self, args: list[str], *, cwd: Path | None = None, allow_fail: bool = False) -> str | None:
        self.log('> ' + command_preview(args))
        run = subprocess.run(args, cwd=str(cwd) if cwd else str(ROOT),
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                             text=True, errors='replace', encoding='utf-8')
        if run.returncode:
            if allow_fail:
                return None
            raise RuntimeError(f'Command failed ({run.returncode}): {command_preview(args)}\n{run.stdout[-2500:]}')
        if run.stdout.strip():
            if args[:3] == ['gh', 'auth', 'status']:
                self.log('[OK] GitHub CLI authentication is active (credentials redacted)')
            else:
                self.log(run.stdout.strip()[-2200:])
        return run.stdout.strip()

    def authenticate(self) -> str:
        for app in ('gh', 'git'):
            if not shutil.which(app):
                raise RuntimeError(f'{app} is not installed. Install Git and GitHub CLI, then run gh auth login.')
        self.execute(['gh', 'auth', 'status'])
        login = self.execute(['gh', 'api', 'user', '--jq', '.login'])
        if not login or not REPO_NAME.fullmatch(login):
            raise RuntimeError('Unable to get GitHub account name. Run gh auth login.')
        self.username = login
        self.execute(['gh', 'auth', 'setup-git'])
        self.log('[OK] Authenticated GitHub user: ' + login)
        return login

    def repo_exists(self, repo: str) -> bool:
        return self.execute(['gh', 'repo', 'view', repo, '--json', 'nameWithOwner',
                             '--jq', '.nameWithOwner'], allow_fail=True) is not None

    def publish(self, repo_name: str, create_missing: bool) -> tuple[str, str]:
        if not self.username:
            self.authenticate()
        assert self.username is not None
        repo = f'{self.username}/{check_repo_name(repo_name)}'
        exists = self.repo_exists(repo)
        if not exists:
            if not create_missing:
                raise RuntimeError(f'{repo} does not exist. Enable private-repository creation.')
            self.log('[CREATE] Creating private repository ' + repo)
            self.execute(['gh', 'repo', 'create', repo, '--private',
                          '--description', 'OCR ANVIL X native macOS cloud build source'])
        with tempfile.TemporaryDirectory(prefix='anvilx-cloud-') as temporary:
            checkout = Path(temporary) / 'repo'
            self.execute(['gh', 'repo', 'clone', repo, str(checkout)])
            # Never replace an unrelated repository's content.
            existing_cmake = checkout / 'CMakeLists.txt'
            if existing_cmake.exists() and 'OCR_RUPTURE' not in existing_cmake.read_text(encoding='utf-8'):
                raise RuntimeError(f'{repo} contains a different CMake project. Refusing to overwrite it.')
            default = self.execute(['gh', 'repo', 'view', repo, '--json', 'defaultBranchRef',
                                    '--jq', '.defaultBranchRef.name'], allow_fail=True)
            branch = default.strip() if default and default.strip() not in ('null', '<nil>') else 'main'
            if not REPO_NAME.fullmatch(branch):
                raise RuntimeError(f'Unsafe branch name returned for {repo}: {branch!r}')
            self.execute(['git', 'checkout', '-B', branch], cwd=checkout)
            copy_project(checkout)
            self.execute(['git', 'add', '--', *SOURCE_PATHS], cwd=checkout)
            staged = subprocess.run(['git', 'diff', '--cached', '--quiet'], cwd=str(checkout))
            have_head = subprocess.run(['git', 'rev-parse', '--verify', 'HEAD'],
                                       cwd=str(checkout), stdout=subprocess.DEVNULL,
                                       stderr=subprocess.DEVNULL).returncode == 0
            if staged.returncode != 0 or not have_head:
                self.execute(['git', '-c', 'user.name=OCR ANVIL X Builder',
                              f'-c', f'user.email={self.username}@users.noreply.github.com',
                              'commit', '-m', f'OCR ANVIL X v{VERSION} macOS build source'], cwd=checkout)
            self.execute(['git', 'push', '-u', 'origin', branch], cwd=checkout)
            self.log(f'[OK] Uploaded ANVIL X source to {repo} ({branch})')
        return repo, branch

    def launch(self, repo: str, branch: str, arch: str, request_id: str):
        self.execute(['gh', 'workflow', 'run', WORKFLOW, '-R', repo, '--ref', branch,
                      '-f', f'arch={arch}', '-f', f'request_id={request_id}'])
        self.log(f'[STARTED] {repo} / {arch} / {request_id}')

    def runs(self, repo: str) -> list[dict]:
        payload = self.execute(['gh', 'run', 'list', '-R', repo, '--workflow', WORKFLOW,
                                '--limit', '40', '--json',
                                'databaseId,displayTitle,status,conclusion,headSha,createdAt'])
        return json.loads(payload or '[]')

    def download(self, repo: str, arch: str, run_id: int, request_id: str) -> Path:
        directory = ROOT / 'dist' / 'macOS' / f'v{VERSION}' / arch
        directory.mkdir(parents=True, exist_ok=True)
        self.execute(['gh', 'run', 'download', str(run_id), '-R', repo,
                      '-n', artifact_name(arch, request_id), '-D', str(directory)])
        archive = directory / f'OCR_ANVIL_X_macOS_{arch}_v{VERSION}.tar.gz'
        if not archive.is_file():
            raise RuntimeError(f'GitHub artifact did not contain the expected release archive: {archive}')
        # Verify contents WITHOUT unpacking on Windows, which can lose macOS
        # execute permissions, code signatures or framework symbolic links.
        with tarfile.open(archive, 'r:gz') as bundle:
            members = bundle.getnames()
            if any(name.startswith('/') or '..' in Path(name).parts for name in members):
                raise RuntimeError('Unsafe archive member detected in downloaded artifact')
            required = [f'VST3/OCR ANVIL X.vst3/',
                        f'AU/OCR ANVIL X.component/',
                        f'Standalone/OCR ANVIL X.app/',
                        f'Installer/OCR_ANVIL_X_{VERSION}_{arch}_UNSIGNED.pkg']
            missing = [name for name in required if not any(member.startswith(name) for member in members)]
            if missing:
                raise RuntimeError('Release archive is missing: ' + '; '.join(missing))
        self.log('[DOWNLOADED] ' + str(archive))
        self.log('[INFO] Transfer .tar.gz to the Mac, then extract there to preserve bundle permissions.')
        return archive

    def publish_and_build(self, selected: list[str], names: dict[str, str],
                          create_missing: bool = True, wait_download: bool = True):
        self.authenticate()
        launched: dict[str, tuple[str, str]] = {}
        for arch in selected:
            if self.stop.is_set():
                self.log('[STOPPED] Monitoring/upload stopped by user')
                return
            repo, branch = self.publish(names[arch], create_missing)
            token = uuid.uuid4().hex[:8]
            self.launch(repo, branch, arch, token)
            launched[arch] = (repo, token)
        if not wait_download:
            self.log('[QUEUED] Cloud jobs started. Use DOWNLOAD LATEST when they finish.')
            return
        # Both workflows have been dispatched. Poll and download each on success.
        pending = dict(launched)
        deadline = time.monotonic() + 90 * 60
        previous_states = {}
        while pending and time.monotonic() < deadline:
            if self.stop.is_set():
                self.log('[STOPPED] Local monitoring stopped; cloud jobs continue on GitHub.')
                return
            for arch, (repo, token) in list(pending.items()):
                try:
                    found = matching_run(self.runs(repo), arch, token)
                except Exception as ex:
                    self.log('[WARN] Temporary run-status error: ' + str(ex))
                    continue
                if not found:
                    continue
                status = found.get('status', 'unknown')
                if previous_states.get(arch) != status:
                    self.log(f'[PROGRESS] {arch}: {status}')
                    previous_states[arch] = status
                if status == 'completed':
                    if found.get('conclusion') != 'success':
                        raise RuntimeError(f'{arch} build ended with {found.get("conclusion")}; inspect {repo} Actions logs')
                    self.download(repo, arch, int(found['databaseId']), token)
                    pending.pop(arch)
            if pending:
                self.stop.wait(20)
        if pending:
            raise RuntimeError('Timed out monitoring cloud builds. They may continue on GitHub. Use DOWNLOAD LATEST later.')
        self.log('[SUCCESS] All requested macOS builds downloaded into ' +
                 str(ROOT / 'dist' / 'macOS' / f'v{VERSION}'))

    def download_latest(self, selected: list[str], names: dict[str, str]):
        self.authenticate()
        for arch in selected:
            repo = f'{self.username}/{check_repo_name(names[arch])}'
            found = latest_successful(self.runs(repo), arch)
            if not found:
                raise RuntimeError(f'No successful {arch} cloud build found in {repo}.')
            title = found['displayTitle']
            request_id = title.split(' / ')[-1]
            self.download(repo, arch, int(found['databaseId']), request_id)


class CloudGUI(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title('OCR ANVIL X  /  MAC CLOUD BUILD STUDIO  v' + VERSION)
        self.geometry('1040x710')
        self.minsize(820, 560)
        self.configure(bg='#101116')
        self.events: queue.Queue = queue.Queue()
        self.abort = threading.Event()
        self.running = False
        self.arch = tk.StringVar(value='both')
        self.arm_repo = tk.StringVar(value=REPO_DEFAULTS['arm64'])
        self.intel_repo = tk.StringVar(value=REPO_DEFAULTS['x86_64'])
        self.create_missing = tk.BooleanVar(value=True)
        self.wait_download = tk.BooleanVar(value=True)
        self.status = tk.StringVar(value='Ready. Sign in with gh auth login before launching builds.')
        top = tk.Frame(self, bg='#21151a', height=90)
        top.pack(side='top', fill='x')
        tk.Label(top, text='OCR / ANVIL X', font=('Segoe UI', 23, 'bold'), fg='white',
                 bg='#21151a').pack(side='left', padx=24, pady=18)
        tk.Label(top, text='MAC CLOUD BUILD STUDIO', font=('Segoe UI', 11, 'bold'),
                 fg='#ff4a58', bg='#21151a').pack(side='right', padx=24)
        controls = tk.Frame(self, bg='#101116')
        controls.pack(side='top', fill='x', padx=20, pady=(16, 8))
        tk.Label(controls, text='TARGET MAC ARCHITECTURES', fg='#ff6570',
                 bg='#101116', font=('Segoe UI', 10, 'bold')).pack(anchor='w')
        opts = tk.Frame(controls, bg='#101116')
        opts.pack(anchor='w', pady=(8, 10))
        for label, key in (('Both (two repositories)', 'both'),
                           ('Apple Silicon / M1–M series', 'arm64'), ('Intel / x86_64', 'x86_64')):
            tk.Radiobutton(opts, text=label, variable=self.arch, value=key, fg='white',
                           bg='#101116', selectcolor='#3b2025',
                           activeforeground='white', activebackground='#101116').pack(side='left', padx=(0, 18))
        for label, variable in [('Apple Silicon private repository', self.arm_repo),
                                ('Intel private repository', self.intel_repo)]:
            row = tk.Frame(controls, bg='#101116')
            row.pack(fill='x', pady=5)
            tk.Label(row, text=label, fg='#b8bdc8', bg='#101116', width=29,
                     anchor='w').pack(side='left')
            tk.Entry(row, textvariable=variable, fg='white', bg='#222831',
                     insertbackground='white', font=('Consolas', 10), relief='flat').pack(side='left',
                                                                                                expand=True, fill='x', ipady=6)
        tk.Checkbutton(controls, text='Create missing repositories PRIVATE (requires your confirmation)',
                       variable=self.create_missing, fg='#cbd0db', bg='#101116',
                       selectcolor='#3b2025', activebackground='#101116',
                       activeforeground='white').pack(anchor='w', pady=(9, 1))
        tk.Checkbutton(controls, text='Monitor builds and automatically download finished artifacts',
                       variable=self.wait_download, fg='#cbd0db', bg='#101116',
                       selectcolor='#3b2025', activebackground='#101116',
                       activeforeground='white').pack(anchor='w', pady=1)
        tk.Label(controls, text='Requires installed Git + GitHub CLI (gh auth login). Private repositories may incur GitHub Actions charges.',
                 fg='#9b9fac', bg='#101116', wraplength=920, justify='left').pack(anchor='w', pady=(9, 2))
        actions = tk.Frame(self, bg='#181c24', height=87)
        actions.pack(side='bottom', fill='x')
        actions.pack_propagate(False)
        self.launch_btn = tk.Button(actions, text='UPLOAD + BUILD', command=lambda:self.begin('publish'),
                                    fg='white', bg='#d63345', relief='flat', font=('Segoe UI', 10, 'bold'))
        self.launch_btn.pack(side='left', padx=(18, 6), pady=19, ipadx=12, ipady=8)
        self.download_btn = tk.Button(actions, text='DOWNLOAD LATEST', command=lambda:self.begin('download'),
                                      fg='white', bg='#323a47', relief='flat')
        self.download_btn.pack(side='left', padx=5, pady=19, ipadx=10, ipady=8)
        tk.Button(actions, text='STOP MONITORING', command=self.abort.set, fg='white',
                  bg='#323a47', relief='flat').pack(side='left', padx=5, pady=19, ipadx=6, ipady=8)
        tk.Label(actions, textvariable=self.status, fg='#c4c7d1', bg='#181c24',
                 wraplength=295, justify='left').pack(side='right', padx=14)
        frame = tk.Frame(self, bg='#101116')
        frame.pack(fill='both', expand=True, padx=20, pady=(6, 13))
        tk.Label(frame, text='CLOUD BUILD / DOWNLOAD LOG', fg='#ff6570',
                 bg='#101116', font=('Segoe UI', 10, 'bold')).pack(anchor='w', pady=(0, 7))
        inner = tk.Frame(frame)
        inner.pack(fill='both', expand=True)
        self.log = tk.Text(inner, bg='#090c12', fg='#d1d7e1', font=('Consolas', 9),
                           relief='flat', wrap='word')
        sc = tk.Scrollbar(inner, command=self.log.yview)
        self.log.configure(yscrollcommand=sc.set)
        sc.pack(side='right', fill='y');self.log.pack(side='left', fill='both', expand=True)
        self.after(100, self.pump)
        self.write('Mac cloud builder initialized. Outputs: dist/macOS/v' + VERSION)

    def write(self, message: str):
        self.log.insert('end', message + '\n')
        self.log.see('end')

    def begin(self, mode: str):
        if self.running:
            return
        selected = list(ARCH_LABELS) if self.arch.get() == 'both' else [self.arch.get()]
        names = {'arm64': self.arm_repo.get().strip(), 'x86_64': self.intel_repo.get().strip()}
        try:
            for arch in selected:
                check_repo_name(names[arch])
        except ValueError as ex:
            messagebox.showerror('Invalid repo', str(ex)); return
        if mode == 'publish':
            details = ', '.join(f'{ARCH_LABELS[arch]}: {names[arch]}' for arch in selected)
            if not messagebox.askyesno('Authorize cloud source upload',
                  'Upload ANVIL X source to these GitHub repositories and dispatch macOS builds?\n\n'
                  + details + '\n\nRepositories are created private when missing. GitHub Actions usage may be billed. No local dist/build files are uploaded.'):
                return
        create_missing = self.create_missing.get()
        wait_download = self.wait_download.get()
        self.abort.clear()
        self.running = True
        self.launch_btn.configure(state='disabled')
        self.download_btn.configure(state='disabled')
        self.status.set('Working on cloud builds...')
        def worker():
            engine = CloudEngine(lambda s: self.events.put(('line', s)), self.abort)
            try:
                if mode == 'publish':
                    engine.publish_and_build(selected, names, create_missing, wait_download)
                else:
                    engine.download_latest(selected, names)
                self.events.put(('done', True, 'Operation complete. Check the build log.'))
            except Exception as ex:
                self.events.put(('line', '[ERROR] ' + str(ex)))
                self.events.put(('done', False, str(ex)))
        threading.Thread(target=worker, daemon=True).start()

    def pump(self):
        try:
            while True:
                kind, *data = self.events.get_nowait()
                if kind == 'line':
                    self.write(data[0])
                else:
                    ok, message = data
                    self.running = False
                    self.launch_btn.configure(state='normal')
                    self.download_btn.configure(state='normal')
                    self.status.set(message)
                    if not ok:
                        messagebox.showerror('Cloud builder', message[:1100])
        except queue.Empty:
            pass
        self.after(100, self.pump)


def main():
    if len(sys.argv) >= 2 and sys.argv[1] == '--cli':
        ap = argparse.ArgumentParser(description='OCR ANVIL X GitHub Actions Mac builder')
        ap.add_argument('action', choices=['publish', 'download'], help='Upload/build or download completed artifacts')
        ap.add_argument('--arch', choices=['both', 'arm64', 'x86_64'], default='both')
        ap.add_argument('--arm-repo', default=REPO_DEFAULTS['arm64'])
        ap.add_argument('--intel-repo', default=REPO_DEFAULTS['x86_64'])
        ap.add_argument('--no-create', action='store_true')
        ap.add_argument('--no-wait', action='store_true')
        args = ap.parse_args(sys.argv[2:])
        selected = list(ARCH_LABELS) if args.arch == 'both' else [args.arch]
        names = {'arm64': args.arm_repo, 'x86_64': args.intel_repo}
        engine = CloudEngine()
        try:
            if args.action == 'publish':
                print('This action uploads source to private GitHub repositories and launches billable cloud builds.')
                if input('Type YES to authorize: ').strip() != 'YES':
                    raise SystemExit('Cancelled without making changes.')
                engine.publish_and_build(selected, names, not args.no_create, not args.no_wait)
            else:
                engine.download_latest(selected, names)
        except Exception as ex:
            print('[ERROR]', ex)
            raise SystemExit(1)
    else:
        CloudGUI().mainloop()

if __name__ == '__main__':
    main()
