#!/usr/bin/env python3
"""Exercise firmware selection and real userspace HFS image metadata round trips."""
import hashlib
import importlib.util
import json
from pathlib import Path
import plistlib
import shutil
import struct
import subprocess
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[2]


def module(name, filename):
    spec = importlib.util.spec_from_file_location(name, ROOT/'build'/filename)
    result = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(result)
    return result


hfs = module('hfs_image', 'mk-hfs-root.py')
fetch = module('ios_fetch', 'fetch-ios.py')
identity = module('ios_identity', 'ios-identity.py')
ios_root = module('ios_root', 'prepare-ios-root.py')


class FirmwareTests(unittest.TestCase):
    def setUp(self):
        self.work = ROOT/'out/tests/ios-firmware'
        self.work.mkdir(parents=True, exist_ok=True)
        self.pin = {'product': 'iPhone10,3', 'board': 'd22ap', 'build': '20H392', 'version': '16.7.16'}
        self.payloads = {role: (role+' fixture').encode() for role in ('OS', 'SystemOS', 'AppOS', 'DeviceTree')}
        entries = {}
        for role, key in [('OS', 'OS'), ('SystemOS', 'Cryptex1,SystemOS'),
                          ('AppOS', 'Cryptex1,AppOS'), ('DeviceTree', 'DeviceTree')]:
            entries[key] = {'Info': {'Path': role+'.image'}, 'Digest': hashlib.sha384(self.payloads[role]).digest()}
        self.manifest = {'ProductBuildVersion': '20H392', 'ProductVersion': '16.7.16',
                         'SupportedProductTypes': ['iPhone10,3'], 'BuildIdentities': [
                             {'Info': {'DeviceClass': 'd22ap', 'RestoreBehavior': 'Erase'}, 'Manifest': entries}]}

    def test_correct_identity_and_mismatch_refusal(self):
        self.assertEqual(set(fetch.select_components(self.manifest, self.pin)), set(self.payloads))
        for key in ('product', 'board', 'build', 'version'):
            with self.subTest(key=key), self.assertRaises(ValueError):
                fetch.select_components(self.manifest, {**self.pin, key: 'wrong'})

    def test_component_traversal_refusal(self):
        self.manifest['BuildIdentities'][0]['Manifest']['OS']['Info']['Path'] = '../outside'
        with self.assertRaisesRegex(ValueError, 'unsafe'):
            fetch.select_components(self.manifest, self.pin)

    def test_boot_identity_matches_pinned_manifest(self):
        path = self.work/'BuildManifest.plist'
        path.write_bytes(plistlib.dumps(self.manifest))
        header, digest = identity.identity(path, self.pin)
        self.assertEqual(digest, hashlib.sha384(path.read_bytes()).hexdigest())
        self.assertIn('NOT an authenticated', header)
        with self.assertRaisesRegex(ValueError, 'does not match'):
            identity.identity(path, {**self.pin, 'build': 'wrong'})

    def test_extract_verify_reuse_and_tamper_refusal(self):
        archive = self.work/'fixture.zip'
        target = self.work/'extracted'
        if target.exists():
            shutil.rmtree(target)
        with zipfile.ZipFile(archive, 'w') as package:
            package.writestr('BuildManifest.plist', plistlib.dumps(self.manifest))
            for role, payload in self.payloads.items():
                package.writestr(role+'.image', payload)
        fetch.extract(archive, self.pin, target)
        fetch.extract(archive, self.pin, target)
        self.assertEqual(json.loads((target/'components.json').read_text())['components']['OS']['size'], len(self.payloads['OS']))
        (target/'OS.dmg').write_bytes(b'x'*len(self.payloads['OS']))
        with self.assertRaisesRegex(ValueError, 'digest mismatch'):
            fetch.extract(archive, self.pin, target)


class HfsTests(unittest.TestCase):
    def test_preboot_firmware_copy_has_independent_source(self):
        work = ROOT/'out/tests/ios-assemble'
        if work.exists():
            shutil.rmtree(work)
        points = {role: work/role for role in ('OS', 'SystemOS', 'AppOS')}
        for point in points.values():
            (point/'root').mkdir(parents=True)
        for name in ('sbin/launchd', 'usr/lib/dyld', 'usr/standalone/firmware/test.bin',
                     'System/Library/Caches/com.apple.dyld/dyld_shared_cache_arm64'):
            path = points['OS']/'root'/name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(b'fixture')
        ios_root.WORK.mkdir(parents=True, exist_ok=True)
        digest = 'ab'*48
        items, _, _ = ios_root.assemble(points, digest)
        nodes = {item[4]: item for item in items}
        original = nodes['/usr/standalone/firmware/test.bin']
        duplicate = nodes['/private/preboot/'+digest.upper()+'/usr/standalone/firmware/test.bin']
        self.assertEqual(duplicate[0], 2)
        self.assertEqual(duplicate[5], original[5])
        self.assertEqual(len(nodes), len(items))

    def test_journaled_image_metadata_and_payload(self):
        if not (hfs.TOOLS/'hfs-image').exists():
            self.skipTest('run build/bootstrap-ios-tools.py first')
        work = ROOT/'out/tests/hfs-journaled'
        if work.exists():
            shutil.rmtree(work)
        tree = work/'tree'
        tree.mkdir(parents=True)
        (tree/'hello').write_bytes(b'journaled root payload')
        items, data = hfs.entries(tree, True)
        image = work/'root.hfs'
        hfs.create_items(items, data, image, 64, journaled=True)
        with image.open('rb') as stream:
            stream.seek(1024)
            header = stream.read(512)
        self.assertEqual(header[:2], b'HX')
        self.assertTrue(struct.unpack_from('>I', header, 4)[0] & 0x2000)
        self.assertGreater(struct.unpack_from('>I', header, 12)[0], 0)
        self.assertEqual(subprocess.check_output([str(hfs.TOOLS/'hfsplus'), str(image), 'cat', '/hello']),
                         b'journaled root payload')
        self.assertTrue(json.loads(image.with_name(image.name+'.json').read_text())['journaled'])

    def test_filename_normalization_and_bounds(self):
        self.assertEqual(hfs.hfs_name('é😀:name'), 'e\u0301😀:name')
        self.assertEqual(hfs.hfs_name('a\u0315\u0300'), 'a\u0300\u0315')
        self.assertEqual(hfs.hfs_name('\u212b'), '\u212b')
        self.assertEqual(hfs.hfs_name('\uf900'), '\uf900')
        for name in ('', '..', 'x/y', 'x\0y', '😀'*128):
            with self.subTest(name=name), self.assertRaises(ValueError):
                hfs.hfs_name(name)

    def test_normalization_collision(self):
        tree = ROOT/'out/tests/hfs-collision'
        tree.mkdir(parents=True, exist_ok=True)
        (tree/'é').write_bytes(b'one')
        (tree/'e\u0301').write_bytes(b'two')
        with self.assertRaisesRegex(ValueError, 'normalization collision'):
            hfs.entries(tree)

    def test_real_image_unicode_symlink_mode_and_payload(self):
        if not (hfs.TOOLS/'hfs-image').exists():
            self.skipTest('run build/bootstrap-ios-tools.py first')
        work = ROOT/'out/tests/hfs-roundtrip'
        if work.exists():
            shutil.rmtree(work)
        tree = work/'tree'
        (tree/'sbin').mkdir(parents=True)
        payload = bytes(range(256))*4099
        (tree/'sbin/é😀:init').write_bytes(payload)
        (tree/'sbin/é😀:init').chmod(0o751)
        (tree/'init').symlink_to('sbin/é😀:init')
        image = work/'root.hfs'
        hfs.create(tree, image, 40, True)
        data = subprocess.check_output([str(hfs.TOOLS/'hfsplus'), str(image), 'cat', '/sbin/e\u0301😀:init'])
        self.assertEqual(data, payload)
        listing = subprocess.check_output([str(hfs.TOOLS/'hfsplus'), str(image), 'ls', '/sbin'], text=True)
        self.assertRegex(listing, r'100751\s+0\s+0\s+1049344')
        subprocess.run([str(hfs.TOOLS/'fsck.hfsplus'), '-f', '-n', str(image)], check=True)
        with self.assertRaisesRegex(ValueError, 'overwrite'):
            hfs.create(tree, image, 40, True)
        with self.assertRaisesRegex(ValueError, 'too small'):
            hfs.create(tree, work/'small.hfs', 1, True)

    def test_allocation_above_4g_preserves_volume_metadata(self):
        if not (hfs.TOOLS/'hfs-image').exists():
            self.skipTest('run build/bootstrap-ios-tools.py first')
        work = ROOT/'out/tests/hfs-large-offset'
        if work.exists():
            shutil.rmtree(work)
        tree = work/'tree'
        tree.mkdir(parents=True)
        payload = bytes(range(256))*128
        (tree/'high-file').write_bytes(payload)
        image, manifest = work/'sparse.hfs', work/'entries.bin'
        size = 6*1024**3
        with image.open('xb') as stream:
            stream.truncate(size)
        subprocess.run([str(hfs.TOOLS/'mkfs.hfsplus'), '-s', str(image)], check=True)
        # Move the allocation hint just above 4 GiB without filling four GiB.
        # A 32-bit multiplication used to zero the low allocation bitmap here.
        with image.open('r+b') as stream:
            for header in (1024, size-1024):
                stream.seek(header+52)
                stream.write(struct.pack('>I', 0x100001))
        items, _ = hfs.entries(tree, True)
        hfs.manifest_write(manifest, items)
        subprocess.run([str(hfs.TOOLS/'hfs-image'), str(image), str(manifest)], check=True)
        self.assertEqual(subprocess.check_output([str(hfs.TOOLS/'hfsplus'), str(image), 'cat', '/high-file']), payload)
        subprocess.run([str(hfs.TOOLS/'fsck.hfsplus'), '-f', '-n', str(image)], check=True)


if __name__ == '__main__':
    unittest.main()
