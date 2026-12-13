"""Compile the shipped Ranked guide texts against the catalog, including the Portuguese path."""
from pathlib import Path
import os,re,shutil,subprocess,tempfile,unittest

ROOT=Path(__file__).resolve().parents[3]

def guide_texts():
    """Every heading and paragraph handed to Tb_RuleBlock in the Ranked guide (src/menu/port_tbo.c)."""
    source=(ROOT/'src/menu/port_tbo.c').read_text(encoding='utf-8')
    start=source.index('Ps_Text(28, 78, "How Ranked Works"');end=source.index('\n}\n',start)
    texts=re.findall(r'"((?:[^"\\]|\\.)*)"',source[start:end])
    return [t for t in texts if len(t)>3 and t!='How Ranked Works']

class RankedRulesTests(unittest.TestCase):
    def test_every_active_guide_page_has_both_translations(self):
        cc=shutil.which('gcc') or shutil.which('cc')
        if not cc:self.skipTest('C compiler required')
        texts=guide_texts()
        self.assertGreaterEqual(len(texts),8)
        table=',\n'.join('"'+t+'"' for t in texts)
        code=r'''
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "online_language.h"
static int language;
int Port_GameProfileEnglish(void){return language==0;}
int Port_GameProfilePortuguese(void){return language==2;}
static const char *const texts[]={
'''+table+r'''
};
int main(){
for(unsigned i=0;i<sizeof(texts)/sizeof(texts[0]);i++){
  for(language=1;language<=2;language++){
    const char *translated=PortOnline_Text(texts[i]);
    if(!translated||!strcmp(texts[i],translated)){printf("untranslated (%d): %s\n",language,texts[i]);return 1;}
    assert(strlen(translated)<1024);
  }
}
language=2;assert(!strcmp(PortOnline_Text("Collection: %d/7"),"Cole\xc3\xa7\xc3\xa3o: %d/7"));
language=1;assert(!strcmp(PortOnline_Text("Collection: %d/7"),"Colecci\xc3\xb3n: %d/7"));
PortOnline_Raw(1);{char raw[]="Collection: %d/7";assert(PortOnline_Text(raw)==raw);}
PortOnline_Raw(0);
puts("PASS: Ranked guide, ES/EN/PT and profile labels");
return 0;
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp);src=p/'guide.c';exe=p/('guide.exe' if os.name=='nt' else 'guide')
            src.write_text(code,encoding='utf-8')
            opts={'creationflags':0x08000000} if os.name=='nt' else {}
            result=subprocess.run([cc,'-w','-std=c99','-I'+str(ROOT/'port/src/gs'),str(src),str(ROOT/'port/src/gs/online_language.c'),'-o',str(exe)],capture_output=True,text=True,**opts)
            self.assertEqual(result.returncode,0,result.stderr)
            env={k:v for k,v in os.environ.items() if k not in ('BT4_RENDER_TEST','BT4_UI_LANGUAGE_TEST')}
            result=subprocess.run([str(exe)],env=env,capture_output=True,text=True,timeout=10,**opts)
            self.assertEqual(result.returncode,0,result.stdout+result.stderr)

if __name__=='__main__':unittest.main()
