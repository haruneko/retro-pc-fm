// 直した後の「レジスタを書く順」(DESIGN 4.1, 4.3, 4.4)の試作。1 チャンネル。
// 決まり: 鍵を押す前に、最後に「離す」と書いてからチップが 1 回以上進んでいること。待っている間は、そのチャンネルに何も書かない。
//         鍵を押す瞬間に「鳴っている音」(音程とベロシティの分)を写し、変わったレジスタを書いてから押す。F-Number は上位と下位の組。
#include "ymfm_opn.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <cstdint>
using namespace ymfm;
static const int SL[4]={0,8,4,12};
static const int FN[12]={618,655,694,735,779,825,874,926,981,1040,1102,1167};
struct W{long host; long chip; int reg, val;};
struct Drv { ymfm_interface intf; ym2203 chip{intf}; std::vector<W> log; long host=0, chips=0; int64_t acc=0; int fs;
  int cache[256]; int fcache=-1;      // レジスタの控え(-1 = まだ書いていない)。F-Number と BLOCK は 14 ビットの組で 1 つ
  bool chipKeyDown=false;             // 最後に $28 に書いたのが「押す」か
  bool offNotClocked=false;           // 「離す」と書いた後、チップがまだ進んでいない
  bool pendingOn=false; int pendPitch=0, pendTlAdd=0;   // 来た音(待ち)
  int sndPitch=60, sndTlAdd=0;        // 鳴っている音
  int peak=0;
  Drv(int fs_):fs(fs_){ chip.set_fidelity(OPN_FIDELITY_MIN); chip.reset(); for(int&c:cache)c=-1; }
  void w(int r,int d){ chip.write_address(r); chip.write_data(d); log.push_back({host,chips,r,d}); }
  void wc(int r,int d){ if(cache[r]!=d){ cache[r]=d; w(r,d);} }
  void writeTone(){ wc(0xB0,(5<<3)|4); static const int op[4][9]={{31,8,0,7,2,38,1,1,0},{31,7,2,7,2,2,1,1,0},{31,14,0,7,4,45,1,14,0},{31,9,3,7,3,10,1,1,0}};
    for(int o=0;o<4;o++){int a=SL[o]; bool car=(o==1||o==3); int tl=op[o][5]+(car?sndTlAdd:0); if(tl>127)tl=127;
      wc(0x30+a,(op[o][8]<<4)|op[o][7]); wc(0x40+a,tl); wc(0x50+a,(op[o][6]<<6)|op[o][0]); wc(0x60+a,op[o][1]); wc(0x70+a,op[o][2]); wc(0x80+a,(op[o][4]<<4)|op[o][3]); wc(0x90+a,0);} }
  void writeF(){ int block=sndPitch/12-1, f=FN[sndPitch%12]; int v=(block<<11)|f; if(v!=fcache){ fcache=v; w(0xA4,v>>8); w(0xA0,v&255);} }
  void press(){ sndPitch=pendPitch; sndTlAdd=pendTlAdd; writeTone(); writeF(); w(0x28,0xF0); chipKeyDown=true; pendingOn=false; }
  void keyOff(){ if(chipKeyDown){ w(0x28,0x00); chipKeyDown=false; offNotClocked=true; } pendingOn=false; }
  void keyOn(int pitch,int tlAdd){ pendPitch=pitch; pendTlAdd=tlAdd; pendingOn=true;
    if(chipKeyDown){ w(0x28,0x00); chipKeyDown=false; offNotClocked=true; }
    if(!offNotClocked) press(); }          // 待ちが要らなければ、このサンプルで押す
  void renderOne(){ // ホストの 1 サンプル
    acc+=166400; while(acc>=3LL*fs){ acc-=3LL*fs; ym2203::output_data o[3]; chip.generate(o,3); chips++; int x=abs(o[0].data[0]); if(x>peak)peak=x;
      offNotClocked=false; if(pendingOn) press(); }
    host++; }
};
int main(){
  for(int fs: {44100,96000,192000}){
    int worst=99999, waits=0, nowrite=1;
    for(int phase=0; phase<40; phase++){       // チップとホストの時間のずれを変えて試す
      Drv d(fs); for(int i=0;i<phase;i++) d.renderOne();
      d.keyOn(60,0); for(int i=0;i<fs*3/4;i++) d.renderOne();      // 鳴らして、少し減らす
      d.keyOff(); d.renderOne();                                    // サンプル n で離す
      size_t l0=d.log.size(); long c0=d.chips;
      d.keyOn(72,8);                                                // サンプル n+1 で別の音(1 オクターブ上、弱め)
      bool waited = d.pendingOn; if(waited) waits++;
      // 待っている間に、新しい音の値(F-Number、TL)が書かれていないこと
      if(waited) for(size_t i=l0;i<d.log.size();i++) nowrite=0;
      d.peak=0; for(int i=0;i<fs/20;i++) d.renderOne();
      // 押した時の並び: (TL...) -> $A4 -> $A0 -> $28、かつ「離す」と「押す」の間にチップが 1 回以上
      long offChip=-1,onChip=-1; int a4=-1,a0=-1,k=-1; for(size_t i=0;i<d.log.size();i++){ auto&w=d.log[i]; if(w.reg==0x28&&w.val==0x00) offChip=w.chip; if(i>=l0){ if(w.reg==0xA4)a4=i; if(w.reg==0xA0)a0=i; if(w.reg==0x28&&w.val==0xF0){k=i; onChip=w.chip;} } }
      if(!(a4>=0&&a4<a0&&a0<k&&onChip>offChip)) { printf("fs %d phase %d: 並びが違う a4 %d a0 %d key %d off@%ld on@%ld\n",fs,phase,a4,a0,k,offChip,onChip); return 1; }
      if(d.peak<worst) worst=d.peak;
    }
    printf("fs %6d: 40 通りのずれ。離した次のサンプルで別の音 -> 待ちが入った回数 %d、待ちの間の書き込み %s、鳴らし直し後の山の最小 %d(弱めの音。鳴らし直しなら約 5000 以上)\n", fs, waits, nowrite?"なし":"あり", worst);
  }
  // どう区切っても同じ(この試作はサンプル単位なので、列が毎回同じかだけを見る)
  { Drv a(96000), b(96000); for(Drv* d: {&a,&b}){ d->keyOn(60,0); for(int i=0;i<1000;i++) d->renderOne(); d->keyOn(64,3); for(int i=0;i<1000;i++) d->renderOne(); d->keyOff(); for(int i=0;i<10;i++) d->renderOne(); }
    bool same=a.log.size()==b.log.size(); for(size_t i=0;same&&i<a.log.size();i++) same = a.log[i].host==b.log[i].host && a.log[i].reg==b.log[i].reg && a.log[i].val==b.log[i].val;
    printf("書き込みの列は 2 回とも同じ: %s (%zu 個)\n", same?"はい":"いいえ", a.log.size());
    printf("最初の発音の列:"); for(size_t i=0;i<a.log.size()&&a.log[i].host==0;i++) printf(" $%02X=%02X",a.log[i].reg,a.log[i].val); printf("\n");
    printf("鳴らし直し(E4、TL +3)の列:"); for(auto&w:a.log) if(w.host>=1000&&w.host<1010) printf(" [h%ld c%ld] $%02X=%02X",w.host,w.chip,w.reg,w.val); printf("\n"); }
}
