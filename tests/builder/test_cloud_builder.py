#!/usr/bin/env python3
"""Pure offline tests for the Windows GUI / Mac cloud build coordination."""
import importlib.util
import json
import os
import io
import tarfile
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

PROJECT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('mac_cloud_builder', PROJECT / 'mac_cloud_builder.py')
cloud = importlib.util.module_from_spec(spec)
spec.loader.exec_module(cloud)

class CloudBuilderTests(unittest.TestCase):
    def test_repo_name_rules(self):
        self.assertEqual(cloud.check_repo_name('ANVIL-X-arm64'), 'ANVIL-X-arm64')
        for bad in ['../outside', 'foo/bar', 'bad repo', 'repo.git', '', 'x'*101]:
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                cloud.check_repo_name(bad)

    def test_request_ids_and_artifacts(self):
        name = cloud.artifact_name('arm64', 'abcd1234')
        self.assertEqual(name, 'OCR-ANVIL-X-macOS-arm64-abcd1234')
        with self.assertRaises(ValueError):
            cloud.artifact_name('windows', 'abcd1234')

    def test_run_match_prevents_accidental_download(self):
        runs = [{'displayTitle':'ANVIL X x86_64 / abcd1234','databaseId':2,'conclusion':'success'},
                {'displayTitle':'ANVIL X arm64 / deadbeef','databaseId':1,'conclusion':'success'},
                {'displayTitle':'ANVIL X arm64 / 00112233','databaseId':3,'conclusion':'failure'}]
        self.assertEqual(cloud.matching_run(runs, 'arm64', 'deadbeef')['databaseId'],1)
        self.assertIsNone(cloud.matching_run(runs, 'arm64', 'abcd1234'))
        self.assertEqual(cloud.latest_successful(runs, 'arm64')['databaseId'],1)
        self.assertEqual(cloud.latest_successful(runs, 'x86_64')['databaseId'],2)

    def test_whitelist_copies_only_source(self):
        with tempfile.TemporaryDirectory() as td:
            out = Path(td)
            cloud.copy_project(out)
            self.assertTrue((out/'.github/workflows/mac-cloud.yml').exists())
            self.assertTrue((out/'Assets/Procedural/reactor_hero.png').exists())
            self.assertTrue((out/'Assets/Procedural/knob_large.png').exists())
            self.assertFalse((out/'Assets/anvil_x_reference.png').exists())
            self.assertTrue((out/'src/PluginProcessor.cpp').exists())
            self.assertFalse((out/'dist').exists())
            self.assertFalse((out/'build').exists())
            self.assertFalse((out/'.git').exists())

    def test_cloud_launch_builds_arch_specific_dispatch(self):
        executed = []
        e = cloud.CloudEngine(logger=lambda _:None)
        def fake_execute(args, **kwargs):
            executed.append(args)
            return ''
        with patch.object(e,'execute',side_effect=fake_execute):
            e.launch('me/ocr-arm','main','arm64','c001d00d')
        self.assertIn('arch=arm64', executed[0])
        self.assertIn('request_id=c001d00d', executed[0])
        self.assertIn('mac-cloud.yml', executed[0])

    def test_download_checks_expected_bundle_paths(self):
        e = cloud.CloudEngine(logger=lambda _: None)
        with tempfile.TemporaryDirectory() as td:
            with patch.object(cloud,'ROOT',Path(td)):
                def fake_execute(args, **kwargs):
                    dest = Path(args[args.index('-D')+1])
                    archive = dest/f'OCR_ANVIL_X_macOS_arm64_v{cloud.VERSION}.tar.gz'
                    with tarfile.open(archive,'w:gz') as tar:
                        for name in ('VST3/OCR ANVIL X.vst3/Contents/MacOS/ANVIL X',
                                     'AU/OCR ANVIL X.component/Contents/MacOS/ANVIL X',
                                     'Standalone/OCR ANVIL X.app/Contents/MacOS/OCR ANVIL X',
                                     f'Installer/OCR_ANVIL_X_{cloud.VERSION}_arm64_UNSIGNED.pkg'):
                            blob = b'fake file'
                            info=tarfile.TarInfo(name)
                            info.size=len(blob)
                            tar.addfile(info,io.BytesIO(blob))
                with patch.object(e,'execute',side_effect=fake_execute):
                    out=e.download('me/ocr-arm','arm64',42,'aabbccdd')
                self.assertTrue(out.is_file())
                self.assertEqual(out.suffixes[-2:],['.tar','.gz'])

    def test_both_repos_dispatch_before_completion_checks(self):
        events=[]
        e=cloud.CloudEngine(logger=lambda _:None)
        with patch.object(e, 'authenticate', return_value='tester'), \
             patch.object(e, 'publish', side_effect=lambda name, create: (f'tester/{name}','main')) as published, \
             patch.object(e, 'launch', side_effect=lambda repo, branch, arch, token: events.append(('launch',arch))), \
             patch.object(e, 'runs', side_effect=lambda repo: [
                {'displayTitle': f'ANVIL X {"arm64" if repo.endswith("ARM64") else "x86_64"} / '
                 + tokens['arm64' if repo.endswith('ARM64') else 'x86_64'],
                 'status':'completed','conclusion':'success','databaseId':14}]), \
             patch.object(e, 'download', side_effect=lambda repo, arch, run_id, token: events.append(('download',arch))):
            # Capture unpredictable request IDs while preserving the run-title match.
            tokens={}
            old_launch=e.launch.side_effect
            def wrapped_launch(repo,branch,arch,token):
                tokens[arch]=token
                old_launch(repo,branch,arch,token)
            e.launch.side_effect=wrapped_launch
            e.publish_and_build(['arm64','x86_64'],cloud.REPO_DEFAULTS,wait_download=True)
        self.assertEqual(events[:2], [('launch','arm64'),('launch','x86_64')])
        self.assertEqual(set(events[2:]),{('download','arm64'),('download','x86_64')})

if __name__=='__main__':
    unittest.main()
