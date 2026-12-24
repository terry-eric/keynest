"""Inspect the USB configuration actually linked by ESP-IDF (requires pyelftools)."""
from pathlib import Path
import sys
from elftools.elf.elffile import ELFFile
folder=Path(sys.argv[1]) if len(sys.argv)>1 else Path('firmware/keyboard/.pio/build/pcb2_s3')
with open(folder/'firmware.elf','rb') as f:
 e=ELFFile(f)
 table=e.get_section_by_name('.symtab')
 def find(name):
  return next(s for s in table.get_symbol_by_name(name) if s['st_size'])
 def raw(name):
  s=find(name)
  sec=e.get_section(s['st_shndx'])
  start=s['st_value']-sec['sh_addr']
  return sec.data()[start:start+s['st_size']]
 c=raw('configuration')
 dev=raw('descriptor_dev_default')
 print(dev.hex(' '),len(c))
 assert dev[4:8]==bytes([239,2,1,64]) and dev[8:12]==bytes.fromhex('3a301540')
 assert c[:2]==bytes([9,2]) and int.from_bytes(c[2:4],'little')==len(c) and c[4]==6
 for name in ['kn_audio_process','tud_sof_cb','usbd_app_driver_get_cb','usbd_edpt_iso_alloc','usbd_edpt_iso_activate','tud_suspend_cb','tud_resume_cb','usb_keyboard_tick']:
  assert find(name)['st_size']>5
 for name in ['out_buf','in_buf']:
  addr=find(name)['st_value']
  assert 0x3fc80000<=addr<0x3fd00000 and addr%4==0
 assert find("piano_pcm")["st_size"]==499208
 assert find("piano_pcm")["st_value"]>=0x3c000000 and find("piano_pcm")["st_value"]<0x3d000000
 image=(folder/'firmware.bin').read_bytes()
 assert image[3]>>4==2 and image[80:112].split(b"\0")[0]==b"pcb2_keypad"
 assert b"keynest-pcb2-s3\0" in image and b"ZTS6672\0" in image
 assert c in image and dev in image and image[48:60].rstrip(b'\0')==b'keynest-v18'
 assert b'KeyNest Speaker\0' in image and b'KeyNest Microphone\0' in image
off=0;des=[];iface=None;eps={};interfaces={};iad=[];streams={};control=[];ids=set()
while off<len(c):
 n,k=c[off:off+2];assert n>=2 and off+n<=len(c)
 v=c[off:off+n];off+=n
 if k==11:iad.append(tuple(v[2:4]))
 if k==4:
  iface=tuple(v[2:4]);interfaces[iface]=v[4]
 if k==5:
  ep=v[2];assert ep not in eps
  eps[ep]=(v[3],int.from_bytes(v[4:6],'little'),v[6])
  interfaces[iface]-=1
 if k==36 and iface==(3,0):
  control.append(v)
  if v[2]!=1:ids.add(v[3])
 if k==36 and iface in [(4,1),(5,1)] and v[2]==2:
  assert v[3]==1 and v[5:8]==bytes([2,16,1]) and int.from_bytes(v[8:],'little')==48000
  streams[iface]=v[4]
assert iad==[(0,2),(3,3)]
assert ids==set(range(1,7)) and sum(map(len,control))==int.from_bytes(control[0][5:7],'little')==71
assert control[0][-3:]==bytes([2,4,5])
assert set(interfaces)=={(i,0) for i in range(6)}|{(4,1),(5,1)} and not any(interfaces.values())
assert streams=={(4,1):2,(5,1):1}
assert set(eps)=={129,2,130,131,4,132} and eps[4]==(9,192,1) and eps[132]==(13,96,1)
assert 14+2*(192//4+1)+2*7+2*7+16+sum((v[1]+3)//4 for k,v in eps.items() if k>127)<=256
print("PASS: linked v18 USB device, CDC/HID/UAC1 IADs, DMA addresses, S3 FIFO budget, 6 interfaces and 48 kHz PCM endpoints",eps)
