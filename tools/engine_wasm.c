// WebAssembly build of the Goldberg chess engine (standard rules), for the computer opponent.
#include <stdint.h>
#include <stddef.h>
void*memset(void*d,int c,size_t n){unsigned char*p=d;while(n--)*p++=(unsigned char)c;return d;}
void*memcpy(void*d,const void*s,size_t n){unsigned char*p=d;const unsigned char*q=s;while(n--)*p++=*q++;return d;}
void*memmove(void*d,const void*s,size_t n){unsigned char*p=d;const unsigned char*q=s;if(p<q)while(n--)*p++=*q++;else{p+=n;q+=n;while(n--)*--p=*--q;}return d;}
#define NO_FILEIO
#define fprintf(...) ((void)0)
#define exit(x) __builtin_trap()
#ifdef OLD_LINES
#include "../../goldberg-deep/tables_old.h"
#else
#ifdef SIDE_PAWNS
#include "../../goldberg-deep/tables_side.h"   /* pawns capture sideways (rule until Dec 2026) */
#else
#include "../../goldberg-deep/tables_std.h"    /* pawns capture one diagonal step forward */
#endif
#endif
#ifdef OPEN
#include "../../goldberg-deep/tables_open_trie.h"
#ifndef OPEN_DQ
#define FULL_QUEEN
#endif
#define NO_SANCT
#endif
#ifndef FULL_QUEEN
#define DRAGONQ
#endif
#ifndef NO_SANCT
#define SANCT
#endif

#define MAXMV 512
#ifdef DRAGONQ
#define DQ_STOP 1
#else
#define DQ_STOP 0
#endif
#ifndef NO_BARE
#define BARE_RULE
#endif
#define BARE_WIN 30000   /* search score of baring the enemy king: above any material, below mate */
static int npc[2]; /* non-king pieces per side, kept up to date by make/unmake */
enum {EMPTY=0,P=1,N=2,A=3,B=4,R=5,Q=6,K=7};
static const char *TN=".PNABRQK";

/* ---------- reverse attack tables ---------- */
static unsigned char KNF[NC][16],KGF[NC][16],PCF[2][NC][8];
typedef struct {unsigned char src,nb,b[2];} DSrc;
static DSrc DF[NC][40];static int DFn[NC];
static void init_rev(void){
  for(int c=0;c<NC;c++){
    for(int i=1;i<=KNIGHTM[c][0];i++){int t=KNIGHTM[c][i];KNF[t][++KNF[t][0]]=c;}
    for(int i=1;i<=KINGM[c][0];i++){int t=KINGM[c][i];KGF[t][++KGF[t][0]]=c;}
    for(int i=1;i<=PCAP0[c][0];i++){int t=PCAP0[c][i];PCF[0][t][++PCF[0][t][0]]=c;}
    for(int i=1;i<=PCAP1[c][0];i++){int t=PCAP1[c][i];PCF[1][t][++PCF[1][t][0]]=c;}
#ifndef OPEN
    for(int r=0;r<6;r++){int L=DIAGS[c][r][0];for(int i=0;i<L;i++){int t=DIAGS[c][r][1+i];
      DSrc d={c,i,{0,0}};for(int j=0;j<i;j++)d.b[j]=DIAGS[c][r][1+j];
      if(DFn[t]>=40){fprintf(stderr,"DF overflow\n");exit(1);} DF[t][DFn[t]++]=d;}}
#endif
  }
}

/* ---------- state ---------- */
static signed char bd[NC];static int stm,kp[2],half;
static uint64_t ZB[NC][16],ZS,hash,noiseKey;
static uint64_t hist[4096];static int hn;
static uint64_t rng=88172645463325252ULL;
static uint64_t xr(void){rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
#define SG(s) ((s)?-1:1)
static inline int own(int v,int s){return s?v<0:v>0;}
static inline int typ(int v){return v<0?-v:v;}

#ifdef HEMIQ
static inline int qok(int c,int s){return s?RING[c]>=5:RING[c]<=4;}
#define PROMO R
#else
#define qok(c,s) 1
#define PROMO Q
#endif

#ifdef OPEN
static int routeHit(const unsigned char*C,const int*K,const unsigned char*Nn,int root,int rn,int t,int v1,int v2,int v3){
  // walk every route out of t; the first piece on each route attacks t if it is one of v1..v3 (routes are reversible)
  int st[512],sp=0;for(int i=0;i<rn;i++)st[sp++]=root+i;
  while(sp){int nd=st[--sp];int v=bd[C[nd]];if(v){if(v==v1||v==v2||v==v3)return 1;continue;}for(int i=0;i<Nn[nd];i++)st[sp++]=K[nd]+i;}
  return 0;}
#endif
static int attacked(int t,int by){ // is cell t attacked by side `by`
  int sg=SG(by);
  for(int i=1;i<=KNF[t][0];i++)if(bd[KNF[t][i]]==sg*N)return 1;
  for(int i=1;i<=KGF[t][0];i++)if(bd[KGF[t][i]]==sg*K)return 1;
  for(int i=1;i<=PCF[by][t][0];i++)if(bd[PCF[by][t][i]]==sg*P)return 1;
#ifdef OPEN
  if(routeHit(LTC,LTK,LTN,LTR[t],LTRN[t],t,sg*R,sg*Q,99))return 1;
#ifdef DRAGONQ
  if(routeHit(DTC,DTK,DTN,DTR[t],DTRN[t],t,sg*B,sg*A,99))return 1;
  for(int i=0;i<DTRN[t];i++)if(bd[DTC[DTR[t]+i]]==sg*Q)return 1;
#else
  if(routeHit(DTC,DTK,DTN,DTR[t],DTRN[t],t,sg*B,sg*A,sg*Q))return 1;
#endif
  return 0;
#endif
  for(int r=0;r<6;r++){int L=LINES[t][r][0];int ok=qok(t,by);for(int i=1;i<=L;i++){int x=LINES[t][r][i],v=bd[x];if(!qok(x,by))ok=0;if(!v)continue;
      if(v==sg*R||(v==sg*Q&&ok))return 1;break;}}
  for(int i=0;i<DFn[t];i++){DSrc*d=&DF[t][i];int v=bd[d->src];if(v!=sg*B&&v!=sg*A&&v!=sg*Q)continue;
#ifdef DRAGONQ
    if(v==sg*Q&&d->nb>0)continue;
#endif
    if(v==sg*Q&&!(qok(t,by)&&(d->nb<1||qok(d->b[0],by))&&(d->nb<2||qok(d->b[1],by))))continue;
    int ok=1;for(int j=0;j<d->nb;j++)if(bd[d->b[j]]){ok=0;break;}if(ok)return 1;}
  return 0;
}

#ifdef SANCT
static inline int immune(int t,int w){return typ(w)==A&&PENT[t]&&!HOLE[t];} // an Abbot on a pentagon can't be captured
#else
#define immune(t,w) 0
#endif
typedef struct {unsigned char f,t,pr;signed char cap;int sc;} Mv;
static int gen(Mv*m,int caps){
  int n=0,s=stm;
  for(int c=0;c<NC;c++){int v=bd[c];if(!v||!own(v,s))continue;int ty=typ(v);
#define ADD(T) do{int _t=(T);int _w=bd[_t];if(_w&&own(_w,s))break;if(_w&&immune(_t,_w))break;if(caps&&!_w)break;m[n].f=c;m[n].t=_t;m[n].cap=_w;m[n].pr=0;n++;}while(0)
    if(ty==P){const signed char*mv=s?PMOVE1[c]:PMOVE0[c];const signed char*cp=s?PCAP1[c]:PCAP0[c];
      for(int i=1;i<=mv[0];i++){int t=mv[i];if(bd[t])continue;int pr=FWD[s][t]<=1;if(caps&&!pr)continue;m[n].f=c;m[n].t=t;m[n].cap=0;m[n].pr=pr;n++;}
      for(int i=1;i<=cp[0];i++){int t=cp[i];int w=bd[t];if(w&&!own(w,s)&&!immune(t,w)){m[n].f=c;m[n].t=t;m[n].cap=w;m[n].pr=FWD[s][t]<=1;n++;}}}
    else if(ty==N){for(int i=1;i<=KNIGHTM[c][0];i++)ADD(KNIGHTM[c][i]);}
    else if(ty==K){for(int i=1;i<=KINGM[c][0];i++)ADD(KINGM[c][i]);}
#ifdef OPEN
    else{static int stamp[NC],sid;sid++;int st[512],sp;
      for(int pass=0;pass<2;pass++){
        if(pass==0&&!(ty==R||ty==Q))continue;if(pass==1&&!(ty==B||ty==A||ty==Q))continue;
        const unsigned char*C=pass?DTC:LTC,*Nn=pass?DTN:LTN;const int*K=pass?DTK:LTK;int root=pass?DTR[c]:LTR[c],rn=pass?DTRN[c]:LTRN[c];
        sp=0;for(int i=0;i<rn;i++)st[sp++]=root+i;
        while(sp){int nd=st[--sp];int t=C[nd],w=bd[t];
          if(!w){if(!caps&&stamp[t]!=sid){stamp[t]=sid;m[n].f=c;m[n].t=t;m[n].cap=0;m[n].pr=0;n++;}if(!(DQ_STOP&&pass&&ty==Q))for(int i=0;i<Nn[nd];i++)st[sp++]=K[nd]+i;continue;}
          if(!own(w,s)&&stamp[t]!=sid){stamp[t]=sid;m[n].f=c;m[n].t=t;m[n].cap=w;m[n].pr=0;n++;}}
      }
    }
#else
    else{
      if(ty==R||ty==Q)for(int r=0;r<6;r++){int L=LINES[c][r][0];for(int i=1;i<=L;i++){int t=LINES[c][r][i],w=bd[t];if(ty==Q&&!qok(t,s))break;
          if(!w){if(!caps){m[n].f=c;m[n].t=t;m[n].cap=0;m[n].pr=0;n++;}continue;}if(!own(w,s)&&!immune(t,w)){m[n].f=c;m[n].t=t;m[n].cap=w;m[n].pr=0;n++;}break;}}
      if(ty==B||ty==A||ty==Q)for(int r=0;r<6;r++){int L=DIAGS[c][r][0];
#ifdef DRAGONQ
        if(ty==Q&&L>1)L=1;
#endif
        for(int i=1;i<=L;i++){int t=DIAGS[c][r][i],w=bd[t];if(ty==Q&&!qok(t,s))break;
          if(!w){if(!caps){m[n].f=c;m[n].t=t;m[n].cap=0;m[n].pr=0;n++;}continue;}if(!own(w,s)&&!immune(t,w)){m[n].f=c;m[n].t=t;m[n].cap=w;m[n].pr=0;n++;}break;}}
    }
#endif
  }
#ifdef OPEN
  return n;
#endif
  int k=0;for(int i=0;i<n;i++){int d=0;for(int j=0;j<k;j++)if(m[j].f==m[i].f&&m[j].t==m[i].t){d=1;break;}if(!d)m[k++]=m[i];}
  return k;
}
typedef struct {signed char mv,cap;int half;uint64_t h;} Und;
static void make(Mv*m,Und*u){
  int s=stm,v=bd[m->f];u->mv=v;u->cap=bd[m->t];u->half=half;u->h=hash;
  hash^=ZB[m->f][v+7];if(u->cap)hash^=ZB[m->t][u->cap+7];
  int nv=m->pr?SG(s)*PROMO:v;bd[m->t]=nv;bd[m->f]=0;hash^=ZB[m->t][nv+7];hash^=ZS;
  if(typ(v)==K)kp[s]=m->t;
  if(u->cap)npc[s^1]--;
  half=(u->cap||typ(v)==P)?0:half+1;stm^=1;hist[hn++]=hash;
}
static void unmake(Mv*m,Und*u){stm^=1;hn--;if(u->cap)npc[stm^1]++;bd[m->f]=u->mv;bd[m->t]=u->cap;if(typ(u->mv)==K)kp[stm]=m->f;half=u->half;hash=u->h;}
static int legal(Mv*m,int n){int k=0;Und u;for(int i=0;i<n;i++){make(&m[i],&u);int ok=!attacked(kp[stm^1],stm);unmake(&m[i],&u);if(ok)m[k++]=m[i];}return k;}
static inline int inCheck(void){return attacked(kp[stm],stm^1);}

/* ---------- evaluation (bot styles) ---------- */
typedef struct {const char*name;int val[8];int mob,adv,press,shelter;} Pers;
static Pers PERS[]={
 {"Balanced",{0,100,300,300,330,480,900,0},4,8,6,10},
 {"Material",{0,100,300,300,330,480,900,0},0,0,0,0},
 {"Attacker",{0,100,300,300,330,480,900,0},3,10,18,4},
 {"Fortress",{0,100,300,300,330,480,900,0},3,4,2,28},
 {"Mobility",{0,100,300,300,330,480,900,0},10,6,3,6},
 {"Net",{0,100,300,300,330,480,900,0},4,8,6,10},   /* style 5: judges positions with the trained network (--net FILE) */
};
#define NPERS 6
#define NET_STYLE 5
static Pers*pe[2];
static int mobility(int c,int ty,int s){int n=0;
  if(ty==N){for(int i=1;i<=KNIGHTM[c][0];i++)if(!own(bd[KNIGHTM[c][i]],s))n++;return n;}
#ifdef OPEN
  {static int stamp[NC],sid;sid++;int st[512],sp;
   for(int pass=0;pass<2;pass++){
    if(pass==0&&!(ty==R||ty==Q))continue;if(pass==1&&!(ty==B||ty==A||ty==Q))continue;
    const unsigned char*C=pass?DTC:LTC,*Nn=pass?DTN:LTN;const int*K=pass?DTK:LTK;int root=pass?DTR[c]:LTR[c],rn=pass?DTRN[c]:LTRN[c];
    sp=0;for(int i=0;i<rn;i++)st[sp++]=root+i;
    while(sp){int nd=st[--sp];int t=C[nd],w=bd[t];if(!own(w,s)&&stamp[t]!=sid){stamp[t]=sid;n++;}if(!w&&!(DQ_STOP&&pass&&ty==Q))for(int i=0;i<Nn[nd];i++)st[sp++]=K[nd]+i;}}
   return n;}
#endif
  if(ty==R||ty==Q)for(int r=0;r<6;r++){int L=LINES[c][r][0];for(int i=1;i<=L;i++){int w=bd[LINES[c][r][i]];if(!w){n++;continue;}if(!own(w,s))n++;break;}}
  if(ty==B||ty==A||ty==Q)for(int r=0;r<6;r++){int L=DIAGS[c][r][0];
#ifdef DRAGONQ
    if(ty==Q&&L>1)L=1;
#endif
    for(int i=1;i<=L;i++){int w=bd[DIAGS[c][r][i]];if(!w){n++;continue;}if(!own(w,s))n++;break;}}
  return n;}
static int evalSide(Pers*p,int s){
  int sc=0,ek=kp[s^1],mk=kp[s];
  for(int c=0;c<NC;c++){int v=bd[c];if(!v)continue;int ty=typ(v);
    if(own(v,s)){sc+=p->val[ty];
      if(ty==P)sc+=p->adv*(7-FWD[s][c]);
      else if(ty!=K){sc+=p->mob*mobility(c,ty,s);int d=DIST[c][ek];if(d<=3)sc+=p->press*(4-d);}}
    else if(ty!=K&&ty!=P){int d=DIST[c][mk];if(d<=3)sc-=p->shelter*(4-d);}
  }
  return sc;}
/* ---------- neural-network evaluation ----------
   net.bin (written by train.py): "GNN1", int32 nIn,h1,h2,h3, then float32 weights
   W1[nIn][h1] b1[h1] W2[h1][h2] b2[h2] W3[h2][h3] b3[h3] W4[h3] b4[1], with clipped-ReLU (0..1) between layers.
   Inputs: one per (piece kind, cell), kinds PNABRQK White 0..6 and Black 7..13, feature = kind*NC+cell,
   plus feature 14*NC when Black is to move. Output: logit of White's expected score; centipawns = logit*NET_SCALE. */
#define NET_SCALE 300.0f
#define NET_IN (14*NC+1)
static int netH1,netH2,netH3;static float*nW1,*nb1,*nW2,*nb2,*nW3,*nb3,*nW4,nb4;
#ifndef NO_FILEIO
static int loadNet(const char*path){
  FILE*f=fopen(path,"rb");if(!f)return 0;char mg[4];int hd[4];
  if(fread(mg,1,4,f)!=4||memcmp(mg,"GNN1",4)||fread(hd,4,4,f)!=4||hd[0]!=NET_IN){fclose(f);return 0;}
  netH1=hd[1];netH2=hd[2];netH3=hd[3];size_t n1=(size_t)NET_IN*netH1,n2=(size_t)netH1*netH2,n3=(size_t)netH2*netH3;
  nW1=malloc(n1*4);nb1=malloc(netH1*4);nW2=malloc(n2*4);nb2=malloc(netH2*4);nW3=malloc(n3*4);nb3=malloc(netH3*4);nW4=malloc(netH3*4);
  int ok=fread(nW1,4,n1,f)==n1&&fread(nb1,4,netH1,f)==(size_t)netH1&&fread(nW2,4,n2,f)==n2&&fread(nb2,4,netH2,f)==(size_t)netH2
        &&fread(nW3,4,n3,f)==n3&&fread(nb3,4,netH3,f)==(size_t)netH3&&fread(nW4,4,netH3,f)==(size_t)netH3&&fread(&nb4,4,1,f)==1;
  fclose(f);return ok;}
#endif
static float netLogit(void){ // White's view
  float a1[1024],a2[256],a3[256];
  for(int j=0;j<netH1;j++)a1[j]=nb1[j];
  for(int c=0;c<NC;c++){int v=bd[c];if(!v)continue;int k=v>0?v-1:6-v;const float*w=nW1+(size_t)(k*NC+c)*netH1;for(int j=0;j<netH1;j++)a1[j]+=w[j];}
  if(stm){const float*w=nW1+(size_t)(14*NC)*netH1;for(int j=0;j<netH1;j++)a1[j]+=w[j];}
  for(int j=0;j<netH1;j++)a1[j]=a1[j]<0?0:a1[j]>1?1:a1[j];
  /* row-wise, skipping zero activations: contiguous memory, and the compiler can vectorise it */
  for(int k=0;k<netH2;k++)a2[k]=nb2[k];
  for(int j=0;j<netH1;j++){float x=a1[j];if(x==0)continue;const float*w=nW2+(size_t)j*netH2;for(int k=0;k<netH2;k++)a2[k]+=x*w[k];}
  for(int k=0;k<netH2;k++)a2[k]=a2[k]<0?0:a2[k]>1?1:a2[k];
  for(int k=0;k<netH3;k++)a3[k]=nb3[k];
  for(int j=0;j<netH2;j++){float x=a2[j];if(x==0)continue;const float*w=nW3+(size_t)j*netH3;for(int k=0;k<netH3;k++)a3[k]+=x*w[k];}
  for(int k=0;k<netH3;k++)a3[k]=a3[k]<0?0:a3[k]>1?1:a3[k];
  float o=nb4;for(int j=0;j<netH3;j++)o+=a3[j]*nW4[j];return o;}
static inline int netEval(void){float cp=netLogit()*NET_SCALE;if(cp>20000)cp=20000;if(cp<-20000)cp=-20000;return stm?-(int)cp:(int)cp;}
// a small per-game, per-position noise (+-7 cp) so games between identical bots differ
static inline int evaluate(void){Pers*p=pe[stm];int v=p==&PERS[NET_STYLE]?netEval():evalSide(p,stm)-evalSide(p,stm^1);
  return v+(int)(((hash^noiseKey)*0x9E3779B97F4A7C15ULL)>>60)-7;}
static int nonPawn(int s){for(int c=0;c<NC;c++){int v=bd[c];if(v&&own(v,s)){int t=typ(v);if(t!=P&&t!=K)return 1;}}return 0;}

/* ---------- search ---------- */
#define INF 1000000
#define MATE 100000
#define MAXPLY 128
static long long nodes;static int stopFlag;static double tStart,tLimit;
extern double js_now(void);
static double now_ms(void){return js_now();}
static inline void tick(void){if((++nodes&2047)==0&&tLimit>0&&now_ms()-tStart>tLimit)stopFlag=1;}
static int repeated(void){for(int i=hn-3;i>=0&&i>=hn-1-half;i-=2)if(hist[i]==hash)return 1;return 0;}

typedef struct {uint64_t k;int v;signed char d,fl;unsigned char f,t;} TE;
static TE*tt;static uint64_t ttMask;
static unsigned char killer[MAXPLY][2][2];static int histH[NC][NC];
static int toTT(int v,int ply){return v>MATE-1000?v+ply:v<-MATE+1000?v-ply:v;}
static int fromTT(int v,int ply){return v>MATE-1000?v-ply:v<-MATE+1000?v+ply:v;}

static void score(Mv*m,int n,int ply,int hf,int ht){
  for(int i=0;i<n;i++){Mv*x=&m[i];
    if(x->f==hf&&x->t==ht)x->sc=1<<30;
    else if(x->cap)x->sc=(1<<28)+16*typ(x->cap)-typ(bd[x->f]);
    else if(x->pr)x->sc=(1<<27);
    else if(ply<MAXPLY&&killer[ply][0][0]==x->f&&killer[ply][0][1]==x->t)x->sc=(1<<26)+1;
    else if(ply<MAXPLY&&killer[ply][1][0]==x->f&&killer[ply][1][1]==x->t)x->sc=(1<<26);
    else x->sc=histH[x->f][x->t];}
}
static inline void pick(Mv*m,int n,int i){int b=i;for(int j=i+1;j<n;j++)if(m[j].sc>m[b].sc)b=j;if(b!=i){Mv t=m[i];m[i]=m[b];m[b]=t;}}

#ifdef OPEN
#define QCAP 6   /* open boards: cap capture/evasion chains, or quiescence search explodes */
#else
#define QCAP 1000
#endif
static int qd;static int qs_in(int a,int b,int ply);
static int qs(int a,int b,int ply){if(qd>=QCAP)return evaluate();qd++;int v=qs_in(a,b,ply);qd--;return v;}
static void recount(void){npc[0]=npc[1]=0;for(int c=0;c<NC;c++){int v=bd[c];if(v&&typ(v)!=K)npc[v<0]++;}}
#ifdef BARE_RULE
/* bare king rule: a side left with only its king (while the other side has more) has lost, 1/4 to 3/4 */
static inline int bareLoss(void){return !npc[stm]&&npc[stm^1];}
#endif
static int qs_in(int a,int b,int ply){
  tick();if(stopFlag)return 0;
#ifdef BARE_RULE
  if(bareLoss())return -BARE_WIN+ply;
#endif
  int chk=inCheck();
  if(ply>=MAXPLY-1)return evaluate();
  int best=-INF;
  if(!chk){int sp=evaluate();if(sp>=b)return sp;if(sp>a)a=sp;best=sp;}
  Mv m[MAXMV];int n=gen(m,!chk);score(m,n,MAXPLY,-1,-1);Und u;int legalN=0;
  for(int i=0;i<n;i++){pick(m,n,i);make(&m[i],&u);if(attacked(kp[stm^1],stm)){unmake(&m[i],&u);continue;}legalN++;
    int v=-qs(-b,-a,ply+1);unmake(&m[i],&u);if(stopFlag)return 0;
    if(v>best)best=v;if(v>a)a=v;if(a>=b)break;}
  if(chk&&!legalN)return -MATE+ply;
  return best;}

static int search(int d,int a,int b,int ply,int canNull){
  if(ply&&(half>=100||repeated()))return 0;
#ifdef BARE_RULE
  if(ply&&bareLoss())return -BARE_WIN+ply;
#endif
  int chk=inCheck();
  if(chk&&ply<MAXPLY-8)d++;                     // check extension
  if(d<=0)return qs(a,b,ply);
  tick();if(stopFlag)return 0;
  if(ply>=MAXPLY-1)return evaluate();
  int pv=b-a>1,a0=a;
  TE*e=&tt[hash&ttMask];int hf=-1,ht=-1;
  if(e->k==hash){hf=e->f;ht=e->t;
    if(!pv&&e->d>=d&&ply){int v=fromTT(e->v,ply);if(e->fl==0)return v;if(e->fl==1&&v>=b)return v;if(e->fl==2&&v<=a)return v;}}
  // null move: give the opponent a free move; if we still beat beta, prune
  if(!pv&&!chk&&canNull&&d>=3&&nonPawn(stm)&&evaluate()>=b){
    int R2=2+d/4;uint64_t h0=hash;stm^=1;hash^=ZS;hist[hn++]=hash;int h1=half;half=0;
    int v=-search(d-1-R2,-b,-b+1,ply+1,0);
    hn--;stm^=1;hash=h0;half=h1;
    if(stopFlag)return 0;
    if(v>=b)return v>MATE-1000?b:v;}
  Mv m[MAXMV];int n=gen(m,0);score(m,n,ply,hf,ht);Und u;
  int best=-INF,bf=-1,bt=-1,legalN=0;
  for(int i=0;i<n;i++){pick(m,n,i);Mv*x=&m[i];
    make(x,&u);if(attacked(kp[stm^1],stm)){unmake(x,&u);continue;}legalN++;
    int gives=attacked(kp[stm],stm^1),quiet=!x->cap&&!x->pr,v;
    if(legalN==1)v=-search(d-1,-b,-a,ply+1,1);
    else{int r=0;
      if(d>=3&&legalN>3&&quiet&&!chk&&!gives){r=1+(legalN>8)+(d>6);if(r>d-2)r=d-2;}
      v=-search(d-1-r,-a-1,-a,ply+1,1);
      if(v>a&&r)v=-search(d-1,-a-1,-a,ply+1,1);
      if(v>a&&v<b)v=-search(d-1,-b,-a,ply+1,1);}
    unmake(x,&u);if(stopFlag)return 0;
    if(v>best){best=v;bf=x->f;bt=x->t;}
    if(v>a)a=v;
    if(a>=b){if(quiet&&ply<MAXPLY){killer[ply][1][0]=killer[ply][0][0];killer[ply][1][1]=killer[ply][0][1];killer[ply][0][0]=x->f;killer[ply][0][1]=x->t;
        histH[x->f][x->t]+=d*d;if(histH[x->f][x->t]>(1<<24))for(int p=0;p<NC;p++)for(int q=0;q<NC;q++)histH[p][q]>>=1;}
      break;}}
  if(!legalN)return chk?-MATE+ply:0;
  e->k=hash;e->v=toTT(best,ply);e->d=d;e->fl=best<=a0?2:best>=b?1:0;e->f=bf;e->t=bt;
  return best;}

// iterative deepening with aspiration windows; returns 0 if no legal move
static int lastDepth,lastScore;
static int think(Mv*out,int maxDepth,double ms){
  Mv m[MAXMV];int n=legal(m,gen(m,0));if(!n)return 0;
  if(n==1){*out=m[0];lastDepth=0;return 1;}
  tStart=now_ms();tLimit=ms;stopFlag=0;
  for(int i=0;i<MAXPLY;i++)killer[i][0][0]=killer[i][0][1]=killer[i][1][0]=killer[i][1][1]=255;
  for(int p=0;p<NC;p++)for(int q=0;q<NC;q++)histH[p][q]>>=2;
  score(m,n,0,-1,-1);for(int i=0;i<n;i++)pick(m,n,i);
  Mv best=m[0];int prev=0;lastDepth=0;
  for(int d=1;d<=maxDepth;d++){
    int w=d>=4?50:INF,a=prev-w,b=prev+w;
    for(;;){
      int alpha=a,bi=-1,bv=-INF;Und u;
      for(int i=0;i<n;i++){make(&m[i],&u);int v;
        if(i==0)v=-search(d-1,-b,-alpha,1,1);
        else{v=-search(d-1,-alpha-1,-alpha,1,1);if(v>alpha&&v<b)v=-search(d-1,-b,-alpha,1,1);}
        unmake(&m[i],&u);if(stopFlag)break;
        if(v>bv){bv=v;bi=i;}if(v>alpha)alpha=v;if(alpha>=b)break;}
      if(stopFlag){if(bi>0&&bv>prev-w)best=m[bi];break;}
      if(bv<=a&&a>-INF){a=-INF;continue;}              // failed low: widen
      if(bv>=b&&b<INF){b=INF;continue;}                 // failed high: widen
      prev=bv;best=m[bi];Mv t=m[bi];memmove(&m[1],&m[0],bi*sizeof(Mv));m[0]=t;lastDepth=d;lastScore=bv;break;}
    if(stopFlag)break;
    if(prev>MATE-1000||prev<-MATE+1000)break;           // mate found
    if(tLimit>0&&now_ms()-tStart>tLimit*0.45)break;       // not enough time for another iteration
  }
  *out=best;return 1;}

// shallow, randomised choice for the opening so games differ
static int openingMove(Mv*out){
  Mv m[MAXMV];int n=legal(m,gen(m,0));if(!n)return 0;Und u;int sc[MAXMV],bv=-INF;tLimit=0;stopFlag=0;
  for(int i=0;i<n;i++){make(&m[i],&u);sc[i]=-search(1,-INF,INF,1,0);unmake(&m[i],&u);if(sc[i]>bv)bv=sc[i];}
  int c[MAXMV],k=0;for(int i=0;i<n;i++)if(sc[i]>=bv-40)c[k++]=i;*out=m[c[xr()%k]];return 1;}


/* ---------- interface for the page ---------- */
#define TTB 19
static TE ttStore[1<<TTB];
static signed char inBoard[NC];
__attribute__((export_name("board"))) signed char*board(void){return inBoard;}
__attribute__((export_name("init"))) void init(void){
  for(int c=0;c<NC;c++)for(int v=0;v<16;v++)ZB[c][v]=xr();ZS=xr();
  init_rev();tt=ttStore;ttMask=((uint64_t)1<<TTB)-1;pe[0]=pe[1]=&PERS[0];}
// board(): NC signed bytes, sign = side (+ White), |v| = 1 P,2 N,3 Abbot,4 B,5 R,6 Q,7 K.
// Returns from*65536+to*256+promo type, or -1 with no legal move. lastDepth/lastScore after.
__attribute__((export_name("think"))) int jthink(int side,int ms,int maxDepth,int seed,int spread){
  for(int c=0;c<NC;c++){bd[c]=inBoard[c];if(bd[c]==K)kp[0]=c;if(bd[c]==-K)kp[1]=c;}
  stm=side;half=0;hn=0;hash=0;for(int c=0;c<NC;c++)if(bd[c])hash^=ZB[c][bd[c]+7];if(stm)hash^=ZS;hist[hn++]=hash;recount();
  rng^=(uint64_t)(seed+1)*2654435761ULL;for(int i=0;i<8;i++)xr();noiseKey=xr();
  memset(tt,0,sizeof ttStore);memset(histH,0,sizeof histH);
  Mv m;int ok;
  if(spread>0){ // easy levels: shallow search, then a random move within `spread` centipawns of the best
    Mv L[MAXMV];int n=legal(L,gen(L,0));if(!n)return -1;Und u;int sc[MAXMV],bv=-INF;tLimit=ms;tStart=now_ms();stopFlag=0;
    for(int i=0;i<n;i++){make(&L[i],&u);sc[i]=-search(maxDepth-1,-INF,INF,1,0);unmake(&L[i],&u);if(sc[i]>bv)bv=sc[i];}
    int c[MAXMV],k=0;for(int i=0;i<n;i++)if(sc[i]>=bv-spread)c[k++]=i;m=L[c[xr()%k]];ok=1;lastDepth=maxDepth;lastScore=bv;
  } else ok=think(&m,maxDepth,ms);
  if(!ok)return -1;
  return m.f*65536+m.t*256+m.pr;}
__attribute__((export_name("depth"))) int jdepth(void){return lastDepth;}
__attribute__((export_name("score"))) int jscore(void){return lastScore;}

/* ---------- network for the page: the page copies the weights in, then picks the style ---------- */
static float netStore[(14*92+1)*256+256+256*32+32+32*32+32+32+1];
__attribute__((export_name("netBuffer"))) float*netBuffer(int h1,int h2,int h3){
  size_t need=(size_t)NET_IN*h1+h1+(size_t)h1*h2+h2+(size_t)h2*h3+h3+h3+1;if(need>sizeof netStore/4||h1>1024||h2>256||h3>256)return 0;
  netH1=h1;netH2=h2;netH3=h3;float*p=netStore;nW1=p;p+=(size_t)NET_IN*h1;nb1=p;p+=h1;nW2=p;p+=(size_t)h1*h2;nb2=p;p+=h2;nW3=p;p+=(size_t)h2*h3;nb3=p;p+=h3;nW4=p;p+=h3;return netStore;}
__attribute__((export_name("netReady"))) void netReady(void){nb4=nW4[netH3];}
__attribute__((export_name("useNet"))) void useNet(int on){pe[0]=pe[1]=&PERS[on?NET_STYLE:0];}
__attribute__((export_name("netTest"))) float netTest(int side){for(int c=0;c<NC;c++)bd[c]=inBoard[c];stm=side;return netLogit();}
