"""Fresh identity, account activation, preservation and interrupted setup."""
import json
import stat
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
sys.path.insert(0, str(Path(__file__).resolve().parent))
import online_setup as setup


class OnlineSetupTests(unittest.TestCase):
    @unittest.skipIf(sys.platform == 'win32', 'Real host symlink fixture runs on Linux')
    def test_real_linux_library_link(self):
        library = self.root / 'library'
        library.mkdir()
        linked = self.root / 'steam-library'
        linked.symlink_to(library, target_is_directory=True)
        runtime = linked / 'runtime'
        runtime.mkdir()
        with self.assertRaises(ValueError):setup.checked(runtime)
        setup.prepare(runtime,{})
        before = (runtime/'online/console.txt').read_bytes()
        setup.prepare(runtime,{})
        self.assertEqual((runtime/'online/console.txt').read_bytes(),before)
        outside = self.root / 'outside'
        outside.mkdir()
        (runtime/'hdd').symlink_to(outside, target_is_directory=True)
        with self.assertRaises(ValueError):setup.checked(runtime/'hdd/Partition0.img',root=runtime)
        self.assertEqual(list(outside.iterdir()),[])

    def test_host_mapping_allowed_through_setup_activation_and_recovery(self):
        original = Path.lstat
        ancestor = self.root.parent
        def mapped(path):
            info = original(path)
            if path == ancestor:
                class Link:
                    st_mode = stat.S_IFLNK
                    st_file_attributes = stat.FILE_ATTRIBUTE_REPARSE_POINT
                return Link()
            return info
        with patch.object(Path, 'lstat', mapped):
            # Preserve the original failure witness: an unbounded check rejects it.
            with self.assertRaises(ValueError):setup.checked(self.root)
            setup.prepare(self.root,{})
            self.request();setup.activate(self.root)
            setup.prepare(self.root,{},True)
            self.test_crash_journal_restores_previous_pair()

    def test_managed_links_rejected_before_read_or_write(self):
        original = Path.lstat
        for target in (self.root,self.root/'online',self.root/'online/console.txt',
                       self.root/'hdd',self.root/'hdd/Partition0.img'):
            self.request();setup.activate(self.root)
            before=(self.root/'hdd/Partition0.img').read_bytes()
            def linked(path):
                if path == target:
                    class Link:
                        st_mode = stat.S_IFDIR
                        st_file_attributes = stat.FILE_ATTRIBUTE_REPARSE_POINT
                    return Link()
                return original(path)
            with self.subTest(target=target),patch.object(Path,'lstat',linked):
                with self.assertRaises(ValueError):setup.prepare(self.root,{})
                with self.assertRaises(ValueError):setup.activate(self.root)
            self.assertEqual((self.root/'hdd/Partition0.img').read_bytes(),before)

    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory(); self.addCleanup(self.tmp.cleanup)
        self.root=Path(self.tmp.name); self.env={}; setup.prepare(self.root,self.env)
        self.console=setup.identity(self.root/'online/console.txt')

    def request(self, name='Fixture'):
        disk=bytearray(6656)
        for sector in range(9,13):
            start=sector*512
            disk[start:start+4]=bytes.fromhex('68251379')
            disk[start+508:start+512]=bytes.fromhex('000055aa')
            total=sum(int.from_bytes(disk[start+i:start+i+4],'little') for i in range(0,512,4))
            while total>>32:total=(total&0xffffffff)+(total>>32)
            disk[start+504:start+508]=(0xffffffff-total).to_bytes(4,'little')
        value=dict(serial=self.console['serial'],gamertag=name,guest_ip='192.168.77.42',disk=disk.hex())
        (self.root/'online/pending.json').write_text(json.dumps(value))
        return value

    def test_identity_is_stable_and_installations_are_distinct(self):
        before=(self.root/'online/console.txt').read_bytes()
        setup.prepare(self.root,{})
        self.assertEqual(before,(self.root/'online/console.txt').read_bytes())
        second=self.root/'second'; second.mkdir();setup.prepare(second,{})
        self.assertNotEqual(before,(second/'online/console.txt').read_bytes())
        self.assertNotIn('UCRR_XBL_GUEST_IP',self.env)

    def test_activation_and_resume_preserve_player_files(self):
        (self.root/'hdd').mkdir(); saved=self.root/'hdd/save.fixture';saved.write_bytes(b'keep')
        settings=self.root/'settings.toml';settings.write_bytes(b'hd_ui = false\n')
        self.request();setup.activate(self.root);env={};setup.prepare(self.root,env,True)
        self.assertEqual(env['UCRR_XBL_GUEST_IP'],'192.168.77.42')
        self.assertEqual(env['UCRR_XBL_RESUME'],'1')
        self.assertEqual(saved.read_bytes(),b'keep');self.assertEqual(settings.read_bytes(),b'hd_ui = false\n')
        self.assertFalse((self.root/'online/pending.json').exists())

    def test_foreign_disk_is_never_overwritten(self):
        (self.root/'hdd').mkdir();disk=self.root/'hdd/Partition0.img';disk.write_bytes(b'original')
        self.request()
        with self.assertRaises(ValueError):setup.activate(self.root)
        self.assertEqual(disk.read_bytes(),b'original')

    def test_native_refreshed_records_load_but_are_not_overwritten(self):
        request=self.request();setup.activate(self.root)
        path=self.root/'hdd/Partition0.img';disk=bytearray(path.read_bytes())
        for sector,name in ((9,'SN.'+self.console['serial']),(12,'Fixture')):
            encoded=name.encode();disk[sector*512+24:sector*512+24+len(encoded)]=encoded
            disk[sector*512+504:sector*512+508]=bytes(4)
            total=sum(int.from_bytes(disk[i:i+4],'little') for i in range(sector*512,(sector+1)*512,4))
            while total>>32:total=(total&0xffffffff)+(total>>32)
            disk[sector*512+504:sector*512+508]=(0xffffffff-total).to_bytes(4,'little')
        path.write_bytes(disk);env={};setup.prepare(self.root,env,True)
        self.assertEqual(env['UCRR_XBL_ACCOUNT_NAME'],'Fixture')
        self.assertEqual(path.read_bytes(),disk)
        self.request('Replacement')
        with self.assertRaises(ValueError):setup.activate(self.root)
        self.assertEqual(path.read_bytes(),disk)
        bad=bytearray(disk);bad[12*512+24]^=1;path.write_bytes(bad)
        with self.assertRaises(ValueError):setup.prepare(self.root,{})

    def test_retail_settings_write_preserves_account_ownership(self):
        self.request();setup.activate(self.root)
        path=self.root/'hdd/Partition0.img';disk=bytearray(path.read_bytes())
        disk[8*512:9*512]=bytes([42])*512;path.write_bytes(disk)
        env={};setup.prepare(self.root,env,True)
        self.assertEqual(env['UCRR_XBL_RESUME'],'1')
        self.assertEqual(path.read_bytes(),disk)
        for offset in (0,7*512,9*512,12*512):
            bad=bytearray(disk);bad[offset]^=1;path.write_bytes(bad)
            with self.assertRaises(ValueError):setup.prepare(self.root,{})
            self.assertEqual(path.read_bytes(),bad)
        path.write_bytes(disk);self.request('Second');setup.activate(self.root)
        setup.prepare(self.root,{})

    def test_rejected_request_leaves_existing_account(self):
        self.request();setup.activate(self.root)
        disk=self.root/'hdd/Partition0.img';before=disk.read_bytes()
        for key,value in (('serial','000000000000'),('guest_ip','8.8.8.8'),('gamertag','../bad'),('disk','00')):
            request=self.request();request[key]=value
            (self.root/'online/pending.json').write_text(json.dumps(request))
            with self.assertRaises(ValueError):setup.activate(self.root)
            self.assertEqual(disk.read_bytes(),before)

    def test_failure_between_disk_and_state_rolls_back(self):
        self.request();setup.activate(self.root)
        state=self.root/'online/account.json';before=state.read_bytes();self.request('Second')
        real=setup.atomic; failed=False
        def write(path,data, **kwargs):
            nonlocal failed
            if path==state and not failed:failed=True;raise OSError('fixture interrupted')
            return real(path,data, **kwargs)
        with patch.object(setup,'atomic',side_effect=write):
            with self.assertRaises(OSError):setup.activate(self.root)
        self.assertEqual(state.read_bytes(),before)
        setup.prepare(self.root,{})

    def test_crash_journal_restores_previous_pair(self):
        self.request();setup.activate(self.root)
        state=self.root/'online/account.json';before=state.read_bytes();backup=self.root/'online/backup-0123456789abcdef';backup.mkdir()
        (backup/'account.json').write_bytes(before)
        (backup/'Partition0.img').write_bytes((self.root/'hdd/Partition0.img').read_bytes())
        state.write_bytes(b'incomplete')
        (self.root/'online/transaction.json').write_text(json.dumps(dict(backup=backup.name,disk='0'*64,state='1'*64)))
        setup.prepare(self.root,{})
        self.assertEqual(state.read_bytes(),before)
        self.assertFalse((self.root/'online/transaction.json').exists())

if __name__=='__main__':unittest.main()
