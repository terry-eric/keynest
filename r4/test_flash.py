import first_flash as ff
from esptool import cmds
import zlib,hashlib
class Device:
    CHIP_NAME="ESP32-S3"
    BOOTLOADER_FLASH_OFFSET=0
    IS_STUB=True
    IMAGE_CHIP_ID=9
    FLASH_SECTOR_SIZE=4096
    FLASH_WRITE_SIZE=16384
    WRITE_FLASH_ATTEMPTS=1
    secure_download_mode=False
    capacity=23
    bad=False
    def __init__(self):
        self.mem=bytearray(b'\xff'*ff.SIZE)
        self.offsets=[]
    def flash_id(self):return self.capacity<<16
    def flash_set_parameters(self,n):assert n==len(self.mem)
    def get_secure_boot_enabled(self):return False
    def get_encrypted_download_disabled(self):return False
    def get_flash_encryption_enabled(self):return False
    def get_chip_revision(self):return 2
    def get_major_chip_version(self):return 0
    def get_minor_chip_version(self):return 2
    def flash_md5sum(self,a,n):return hashlib.md5(self.mem[a:a+n]).hexdigest()
    def flash_defl_begin(self,n,l,addr):
        self.offsets.append(addr)
        self.a=addr
        self.z=zlib.decompressobj()
        return (l+16383)//16384
    def flash_defl_block(self,data,seq,timeout):
        block=self.z.decompress(data)
        self.mem[self.a:self.a+len(block)]=block
        self.a+=len(block)
    def read_reg(self,*args,**kwargs):return 0
    def flash_begin(self,n,addr):assert n==0
    def flash_defl_finish(self,r):assert not r
    def read_flash(self,a,n):return self.mem[a:a+n] if not self.bad else b""
def reject(dev,expected):
    try: ff.program(dev,cmds,ff.images(),True)
    except SystemExit as ex:
        assert expected in str(ex),ex
    else: raise AssertionError(expected)
d=Device()
d.capacity=22
reject(d,'8MB')
d.capacity=23
d.mem[-1]=1
reject(d,'not blank')
d.mem[-1]=255
ff.program(d,cmds,ff.images(),False)
assert not d.offsets
ff.program(d,cmds,ff.images(),True)
assert d.offsets==[0,32768,65536]
assert d.mem[0x9000:0x10000]==b'\xff'*0x7000
assert d.mem[0x210000:]==b'\xff'*(ff.SIZE-0x210000)
d=Device()
d.bad=True
reject(d,"Readback failed")
print("PASS: 4MB refusal, nonblank refusal, dry run, esptool write + verification, protected ranges, bad readback")
