"""Compile the real screen code on the host and compare it with the hosted preview."""
import argparse
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

R4=Path(__file__).resolve().parents[1]
ROOT=R4.parent
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--compiler',default=shutil.which('cc') or shutil.which('gcc') or str(ROOT/'.tools/tcc/tcc/tcc.exe'))
parser.add_argument('--cjson',type=Path,default=ROOT/'.tools/platformio/packages/framework-espidf/components/json/cJSON')
args=parser.parse_args()
main=R4/'firmware/keyboard/main'
flags=['-D__cdecl=','-D__stdcall='] if Path(args.compiler).name.lower().startswith('tcc') else []
with tempfile.TemporaryDirectory(prefix='kn-screen-') as folder:
    folder=Path(folder)
    def build(name,sources):
        binary=folder/(name+'.exe')
        subprocess.run([args.compiler,*flags,'-DCJSON_HIDE_SYMBOLS','-I'+str(args.cjson),'-I'+str(main),
                        *map(str,sources),'-o',str(binary)],check=True)
        return str(binary)
    panel=build('panel',[R4/'tools/test-panel.c'])
    subprocess.run([panel],check=True)
    settings=build('settings',[R4/'tools/test-panel-json.c',main/'panel_json.c',args.cjson/'cJSON.c'])
    subprocess.run([settings],check=True)
    usage=build('usage',[R4/'tools/test-usage.c',main/'usage_json.c',args.cjson/'cJSON.c'])
    subprocess.run([usage],check=True)
    cases=folder/'cases.jsonl'
    cases.write_bytes(subprocess.run([panel,'--dump'],check=True,stdout=subprocess.PIPE).stdout+
                      subprocess.run([usage,'--dump'],check=True,stdout=subprocess.PIPE).stdout)
    subprocess.run([sys.executable,str(R4/'tools/test-usage-feed.py'),usage],check=True)
    subprocess.run(['node',str(ROOT/'tools/test-screen.cjs'),str(cases)],check=True)
