// 疑似エコー(DESIGN 3.14)の試作。決まり:
//  入る時: 鍵を離さず、キャリアの TL に「下げる分」を足して書く。
//  Echo Time が経ったら: 鍵を離す。下げた分は、次に鍵を押す時まで足したまま。
//  次の音: 鳴らし直しの手順(離す -> チップ 1 回 -> TL を元の値で書く -> 押す)。
#include "ymfm_opn.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <string>
using namespace ymfm;
static const int SL[4]={0,8,4,12};
static const int CAR[8][4]={{0,0,0,1},{0,0,0,1},{0,0,0,1},{0,0,0,1},{0,1,0,1},{0,1,1,1},{0,1,1,1},{1,1,1,1}};
struct Op{int ar,dr,sr,rr,sl,tl,ks,ml,dt,eg;};
struct ToneDef{ const char* name; int alg,fb; Op op[4]; };
static ToneDef EP   ={"E.Piano(減る音)",4,5,{{31,8,0,7,2,38,1,1,0,0},{31,7,2,7,2,2,1,1,0,0},{31,14,0,7,4,45,1,14,0,0},{31,9,3,7,3,10,1,1,0,0}}};
static ToneDef ORG  ={"Organ 風(減らない音, RR 7)",7,0,{{31,0,0,7,0,20,0,1,0,0},{31,0,0,7,0,24,0,2,0,0},{31,0,0,7,0,30,0,4,0,0},{31,0,0,7,0,127,0,1,0,0}}};
static ToneDef LONGR={"余韻の長い音(減らない, RR 2)",7,0,{{31,0,0,2,0,20,0,1,0,0},{31,0,0,2,0,127,0,1,0,0},{31,0,0,2,0,127,0,1,0,0},{31,0,0,2,0,127,0,1,0,0}}};
static ToneDef SLOWA={"立ち上がりの遅い音(AR 8, RR 4)",7,0,{{8,0,0,4,0,20,0,1,0,0},{31,0,0,4,0,127,0,1,0,0},{31,0,0,4,0,127,0,1,0,0},{31,0,0,4,0,127,0,1,0,0}}};
static int echoAdd(int level){ return (8*level+2)/3; }   // ベロシティの 16 段と同じ表(MUCOM88 の v の段の幅)
struct Sim { ymfm_interface intf; ym2203 chip{intf}; const ToneDef* t; int level; bool keepLowered;
  bool keyDown=false, lowered=false; long n=0; std::vector<int> out;
  Sim(const ToneDef*t_,int level_,bool keep):t(t_),level(level_),keepLowered(keep){ chip.set_fidelity(OPN_FIDELITY_MIN); chip.reset(); }
  void w(int r,int d){ chip.write_address(r); chip.write_data(d); }
  void clock(long k=1){ for(long i=0;i<k;i++){ ym2203::output_data o[3]; chip.generate(o,3); out.push_back(o[0].data[0]); n++; } }
  void writeTL(){ for(int o=0;o<4;o++){ int tl=t->op[o].tl + ((lowered&&CAR[t->alg][o])?echoAdd(level):0); if(tl>127)tl=127; w(0x40+SL[o],tl);} }
  void writeTone(){ w(0xB0,(t->fb<<3)|t->alg); for(int o=0;o<4;o++){int a=SL[o]; auto&p=t->op[o]; w(0x30+a,(p.dt<<4)|p.ml); w(0x50+a,(p.ks<<6)|p.ar); w(0x60+a,p.dr); w(0x70+a,p.sr); w(0x80+a,(p.sl<<4)|p.rr); w(0x90+a,p.eg);} writeTL(); w(0xA4,(4<<3)|(618>>8)); w(0xA0,618&255); }
  void noteOn(){ if(keyDown){ w(0x28,0); keyDown=false; clock(1);} lowered=false; writeTone(); w(0x28,0xF0); keyDown=true; }
  void enterEcho(){ lowered=true; writeTL(); }                       // 鍵は離さない
  void endEcho(){ w(0x28,0); keyDown=false; if(!keepLowered){ lowered=false; writeTL(); } }
  void keyOff(){ w(0x28,0); keyDown=false; }
};
static const double FS=55466.6667;
static long ms(double m){ return (long)(m*FS/1000+0.5); }
static std::vector<int> peaks(const std::vector<int>&o,long from,long to,long win){ std::vector<int> p; for(long a=from;a+win<=to;a+=win){ int pk=0; for(long i=a;i<a+win;i++){int x=abs(o[i]); if(x>pk)pk=x;} p.push_back(pk);} return p; }
int main(){
  bool ok=true;
  for(const ToneDef* t: {&EP,&ORG,&LONGR,&SLOWA}){
    printf("== %s\n",t->name);
    for(int variant=0; variant<2; variant++){   // 0: 下げた分を次に押すまで保つ(設計)  1: Echo Time の後で戻す(比べるため)
      Sim s(t,4,variant==0);
      s.noteOn(); s.clock(ms(300));                 // 300 ms 押す
      long tEnter=s.n; s.enterEcho(); s.clock(ms(400));   // Echo Time 400 ms
      long tEnd=s.n; s.endEcho();
      // 次の音は来ない: 0 が 8192 個続くまで(最長 120 秒)
      int z=0; while(z<8192 && s.n<tEnd+ms(120000)){ s.clock(1); if(s.out.back()==0) z++; else z=0; }
      bool ended = z>=8192;
      auto before=peaks(s.out,tEnter-ms(20),tEnter,ms(20));
      auto p=peaks(s.out,tEnter,s.n,ms(20));
      int rise=0; for(size_t i=1;i<p.size();i++){ int d=p[i]-p[i-1]; if(d>rise) rise=d; }
      printf("  %s: 離す直前の山 %d -> エコーの頭 %d -> 400 ms 後 %d -> その直後 %d。エコーに入ってからの山の上がり(20 ms ごと)の最大 %d。鳴り終わり %s(Echo Time の後 %.2f 秒)\n",
        variant==0?"下げた分を保つ(設計)   ":"後で戻す(比べるため) ", before.back(), p[1], p[19], p[21], rise, ended?"あり":"なし", (s.n-tEnd-8192)/FS);
      if(variant==0){ ok&=ended; ok&=(rise<= (t==&SLOWA? 100000: p[0]/50+2)); }
    }
  }
  // 立ち上がりの途中(100 ms)で離した時: エコーの間もアタックが続く(SSG の試作と同じ形になるか)
  { Sim s(&SLOWA,4,true); s.noteOn(); s.clock(ms(100)); long a=s.n; s.enterEcho(); s.clock(ms(400)); s.endEcho(); s.clock(ms(3000));
    auto p=peaks(s.out,0,s.n,ms(50)); printf("== 立ち上がりの途中で離す(50 ms ごとの山):"); for(size_t i=0;i<20&&i<p.size();i++) printf(" %d",p[i]); printf("\n"); }
  // エコーの途中で次の音: 元の音量に戻る
  { Sim s(&ORG,4,true); s.noteOn(); s.clock(ms(300)); auto full=peaks(s.out,ms(200),ms(300),ms(50)).back(); s.enterEcho(); s.clock(ms(200)); long a=s.n; auto ech=peaks(s.out,a-ms(50),a,ms(50)).back(); s.noteOn(); s.clock(ms(100)); auto re=peaks(s.out,a+ms(50),a+ms(100),ms(50)).back();
    printf("== エコーの途中で次の音: 元 %d、エコー中 %d、次の音 %d\n",full,ech,re); ok&=(abs(re-full)<=full/50); }
  // Echo Time の後(リリース中、下げた分が残っている)に次の音: 元の音量で鳴る
  { Sim s(&LONGR,4,true); s.noteOn(); s.clock(ms(300)); auto full=peaks(s.out,ms(200),ms(300),ms(50)).back(); s.enterEcho(); s.clock(ms(400)); s.endEcho(); s.clock(ms(500)); long a=s.n; s.noteOn(); s.clock(ms(100)); auto re=peaks(s.out,a+ms(50),a+ms(100),ms(50)).back();
    printf("== リリース中に次の音: 元 %d、次の音 %d\n",full,re); ok&=(abs(re-full)<=full/50); }
  printf("下げる段と TL に足す数:"); for(int l=1;l<=15;l++) printf(" %d:%d",l,echoAdd(l)); printf("\n");
  printf(ok?"全部 OK\n":"NG あり\n"); return ok?0:1;
}
