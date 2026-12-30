// Columns game: points g_1 < g_2 < ... are given, every interval must contain exactly one of them. Cliques of at most w intervals, K colours for the Algorithm.
// (On a row A | B | A | B ... of single intervals with cliques of w+1, every interval that crosses one gap sees A and B: what is left is this game.)
// All smallest winning windows with at most S end points inside; the points themselves cost nothing. marks=0: the plain game (test).
#include <bits/stdc++.h>
#include <sys/mman.h>
#include <sys/resource.h>
using namespace std;
typedef unsigned char u8; typedef unsigned short u16; typedef uint32_t u32; typedef uint64_t u64;
static int W,K,SMAX,NM=99,MARKS=1; static const int MK=15; static const u32 NEWC=1u<<15,EDGE=1u<<14,FIX=NEWC|EDGE; static const u32 NONE=0,EPS=1; static const u8 LEAD=1,FNEW=2;
static double now(){ static auto t0=chrono::steady_clock::now(); return chrono::duration<double>(chrono::steady_clock::now()-t0).count(); }
static inline u64 mix(u64 x){ x^=x>>32; x*=0xd6e8feb86659fd93ull; x^=x>>29; x*=0x9fb21c651e98df25ull; x^=x>>32; return x; }
template<class A> static A* room(size_t n){ void*p=mmap(nullptr,n*sizeof(A),PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE,-1,0); if(p==MAP_FAILED){ perror("mmap"); exit(2);} return (A*)p; }
// nodes: P[i] = letters (16 bits) | least cost (8 bits) << 16 | number of children << 24, then the children in the order of the letters; child EPS = complete
static u32*P; static u32 top_=2; static u32*HT; static u64 hmask,hused=0;
static inline int leastn(u32 n){ return n==NONE?99:n==EPS?0:(P[n]>>16&255); }
static void rehash(int b){ u32*old=HT; u64 om=hmask; HT=room<u32>(1ull<<b); hmask=(1ull<<b)-1; if(old){ for(u64 i=0;i<=om;i++) if(old[i]){ u32 n=old[i]; int c=P[n]>>24; u64 h=P[n]; for(int k=1;k<=c;k++) h=mix(h^P[n+k])+k; u64 j=mix(h)&hmask; while(HT[j]) j=(j+1)&hmask; HT[j]=n; } munmap(old,(om+1)*4); } }
static u32 make(const u32*ch){ // ch[0..15]
    u32 m=0,w[17]; int c=0,le=99; for(int j=0;j<16;j++) if(ch[j]!=NONE){ m|=1u<<j; w[++c]=ch[j]; le=min(le,leastn(ch[j])+(j==MK?0:1)); } if(!m) return NONE; w[0]=m|(u32)le<<16|(u32)c<<24;
    u64 h=w[0]; for(int k=1;k<=c;k++) h=mix(h^w[k])+k; u64 j=mix(h)&hmask; while(HT[j]){ if(!memcmp(P+HT[j],w,4*(c+1))) return HT[j]; j=(j+1)&hmask; }
    u32 n=top_; if((u64)top_+c+1>0xfffffff0ull){ puts("too many nodes"); exit(3);} memcpy(P+n,w,4*(c+1)); top_+=c+1; HT[j]=n; if(++hused*2>hmask){ int b=63-__builtin_clzll(hmask+1)+1; rehash(b); } return n; }
static inline u32 child(u32 n,int j){ u32 m=P[n]&0xffff; if(!(m>>j&1)) return NONE; return P[n+1+__builtin_popcount(m&((1u<<j)-1))]; }
// memo: 16 bytes per answer
struct Memo{ u64*t=nullptr; u64 mask=0,used=0; int b=0; void start(int bits){ if(t) munmap(t,(mask+1)*16); b=bits; mask=(1ull<<b)-1; t=room<u64>(2*(mask+1)); used=0; }
    bool find(u64 a,u64 c,u32&r){ for(u64 i=a&mask;;i=(i+1)&mask){ if(!t[2*i]) return false; if(t[2*i]==a && (t[2*i+1]>>32)==(c>>32)){ r=(u32)t[2*i+1]; return true; } } }
    void put(u64 a,u64 c,u32 r){ if(used*3>mask*2){ u64*o=t; u64 om=mask; b++; mask=(1ull<<b)-1; t=room<u64>(2*(mask+1)); for(u64 i=0;i<=om;i++) if(o[2*i]){ u64 j=o[2*i]&mask; while(t[2*j]) j=(j+1)&mask; t[2*j]=o[2*i]; t[2*j+1]=o[2*i+1]; } munmap(o,(om+1)*16); } u64 i=a&mask; while(t[2*i]) i=(i+1)&mask; t[2*i]=a; t[2*i+1]=(c>>32<<32)|r; used++; }
} memo,umemo;
static u32 unite(u32 a,u32 b){ if(a==NONE) return b; if(b==NONE||a==b) return a; if(a==EPS||b==EPS) return EPS; if(a>b) swap(a,b); u64 k=mix((u64)a<<32|b)|1,k2=mix(k^0x9e3779b97f4a7c15ull)^((u64)a<<32); u32 r; if(umemo.find(k,k2,r)) return r; u32 ch[16]; for(int j=0;j<16;j++) ch[j]=unite(child(a,j),child(b,j)); r=make(ch); umemo.put(k,k2,r); return r; }
static u32 minus_(u32 a,u32 b){ if(a==NONE||b==NONE) return a; if(a==b) return NONE; if(a==EPS) return a; if(b==EPS) return NONE; u32 ch[16]; for(int j=0;j<16;j++) ch[j]=minus_(child(a,j),child(b,j)); return make(ch); }
struct It{ u32 n; u8 q,fl; u16 S; }; static inline u64 ord(const It&x){ return (u64)x.n<<16|(u64)x.q<<8|x.fl; }
struct LS{ It a[600]; int n=0; void add(u32 nd,int q,int fl,u32 S){ if(n>=600){ puts("list too long"); exit(3);} a[n++]=It{nd,(u8)q,(u8)fl,(u16)S}; }
    void norm(){ if(n<2) return; sort(a,a+n,[](const It&x,const It&y){return ord(x)<ord(y);}); int m=0; for(int i=1;i<n;i++) if(ord(a[i])==ord(a[m])) a[m].S|=a[i].S; else a[++m]=a[i]; n=m+1; } };
// left cut: o open intervals, a of them (the oldest) contain the last point already
static u32 T[12][12],N[12][12]; static int LE=99; // least cost of any window
static inline void roots(LS&l,int h,int a,int left,u32 S,int fl){ if(h>=W+1) return; if(!MARKS) a=0; u32 t=T[h][a]; if(t!=NONE&&leastn(t)<=left) l.add(t,0,fl,S); t=N[h][a]; if(t!=NONE&&leastn(t)<=left) l.add(t,0,fl|FNEW,S); }
static inline u32 moved(u32 m,int at){ u32 b=(1u<<at)-1; return (m&~(b*2+1))|(m&b)<<1|(m>>at&1); }
struct Pos{ int h,a,ub,left,nm; bool first; int hold,k; bool xold,edge; };
static u64 sits=0; static bool all_=false;
static void keyof(int kind,const Pos&p,const LS&l,u32 C,u32 E,bool nw,u64&a,u64&b){ u64 y=(u64)C|(u64)E<<16|(u64)p.h<<32|(u64)p.a<<36|(u64)p.ub<<40|(u64)p.left<<44|(u64)p.nm<<50|(u64)kind<<57|(u64)nw<<59|(u64)p.first<<60; u64 z= kind? (u64)p.hold|(u64)p.k<<4|(u64)p.xold<<8|(u64)p.edge<<9:0; a=mix(y); b=mix(z+0x1234567*(y>>7)+y); for(int i=0;i<l.n;i++){ u64 x=ord(l.a[i])<<16|l.a[i].S; a=mix(a^x)+0x9e3779b97f4a7c15ull; b=mix(b+x*0xd1342543de82ef95ull)^(a>>13); } a|=1; }
struct Out{ u32 dl=0,doo=0,dn=0; };
static inline void go(const It&x,int j,u32 S,int left,LS&o,Out&d){ // j already the letter in the window's own counting
    int jj=(j>=1&&j!=MK&&j>x.q+1)?x.q+1:j; u32 c=child(x.n,jj); if(c==NONE) return; if(c==EPS){ if(x.fl&LEAD) d.dl|=S; else d.doo|=S; if(x.fl&FNEW) d.dn|=S; return; } if(leastn(c)>left) return;
    int q=x.q; if(jj==0) q++; else if(jj!=MK&&jj<=q) q--; o.add(c,q,x.fl,S); }
static u32 rec(bool open,const Pos&p,const LS&l,u32 C,u32 E,bool nw);
static void settle(const Out&d,u32&C,u32&E,bool&nw,LS&o){ if(C&d.dn) nw=true; E=(E|(C&d.dl))&~d.doo; C&=~(d.dl|d.doo); int m=0; for(int i=0;i<o.n;i++){ It x=o.a[i]; x.S&= (x.fl&LEAD)?C:(C|E); if(x.S) o.a[m++]=x; } o.n=m; }
static bool hopeless(bool open,const Pos&p,const LS&o,u32 C,u32 E){ u32 al=0,le=0; for(int i=0;i<o.n;i++){ al|=o.a[i].S; if(o.a[i].fl&LEAD) le|=o.a[i].S; } u32 miss=C&~al; if(!E&&!le) return true; if(!miss) return false; if(!open) return true; if(p.left+1>=LE) return false; int need=__builtin_popcount(miss&~NEWC)+((miss&NEWC)?K-p.ub:0); return need>min(p.left,W-1-p.k); }
static u32 pre(const Pos&p,const LS&l){
    u64 a,b; keyof(0,p,l,0,0,false,a,b); u32 R; if(memo.find(a,b,R)) return R; sits++; R=NONE; int cl=p.ub-p.h;
    // the new interval begins here
    if(p.h<W){ Pos q=p; q.hold=p.h; q.k=0; q.xold=false; q.edge=p.first; LS o; Out d; u32 C=0; for(int i=p.h;i<p.ub;i++) C|=1u<<i; if(p.ub<K) C|=NEWC; u32 E=q.edge?EDGE:0; bool nw=all_;
        for(int i=0;i<l.n;i++){ const It&x=l.a[i]; for(int r=1;r<=min(x.q+1,cl+1);r++){ u32 S; if(r<=x.q) S= r<=cl? 1u<<(p.h+r-1):0; else { S=0; for(int y=r;y<=cl;y++) S|=1u<<(p.h+y-1); if(p.ub<K) S|=NEWC; } if(r==cl+1&&r<=x.q) S=0; S&=C; if(S) go(x,r,S,p.left+1,o,d); } }
        settle(d,C,E,nw,o); if(C|E){ roots(o,p.h+1,p.a,p.left+1,C|E,q.edge?LEAD:0); o.norm(); if(!hopeless(true,q,o,C,E)) R=unite(R,rec(true,q,o,C,E,nw)); } }
    if(R!=EPS){ u32 ch[16]={0}; 
        auto next=[&](int j){ Pos q=p; q.first=false; int r=j; if(j==0){ q.h--; if(MARKS) q.a--; q.left--; } else if(j==MK){ q.a=q.h; q.nm--; } else { int at=p.h+r-1; if(at==p.ub) q.ub++; q.h++; q.left--; }
            if(q.left<0) return; LS o; Out d; for(int i=0;i<l.n;i++) go(l.a[i],j,1,q.left+2,o,d); if(d.dl|d.doo) return; bool le=false; for(int i=0;i<o.n;i++) if(o.a[i].fl&LEAD) le=true; if(!le) return; roots(o,q.h,q.a,q.left+2,1,0); o.norm(); ch[j]=pre(q,o); };
        if(p.h>0&&(!MARKS||p.a>0)) next(0); if(p.h<W) for(int r=1;r<=cl+(p.ub<K);r++) next(r); if(MARKS&&p.a==0&&p.nm>0) next(MK);
        R=unite(R,make(ch)); }
    memo.put(a,b,R); return R; }
static u32 rec(bool open,const Pos&p,const LS&l,u32 C,u32 E,bool nw){
    if(!open&&!C) return E&&nw?EPS:NONE;
    u64 a,b; keyof(open?1:2,p,l,C,E,nw,a,b); u32 R; if(memo.find(a,b,R)) return R; sits++; R=NONE; int cl=p.ub-p.h;
    if(open&&p.hold==0&&(!MARKS||p.xold)){ LS o; Out d; for(int i=0;i<l.n;i++) go(l.a[i],0,l.a[i].S,p.left,o,d); u32 C2=C,E2=E; bool n2=nw; settle(d,C2,E2,n2,o); if(!C2) R= E2&&n2?EPS:NONE; else { o.norm(); Pos q=p; q.xold=false; if(!hopeless(false,q,o,C2,E2)) R=rec(false,q,o,C2,E2,n2); } }
    if(R!=EPS){ u32 ch[16]={0}; u32 CE=C|E;
        auto next=[&](int r){ Pos q=p; int at=p.h+r-1; u32 S1=CE,S2=0,S3=0; int x2=0,x3=0;
            if(r==0){ q.h--; if(MARKS) q.a--; q.left--; if(open) q.hold--; } else if(r==MK){ q.a=q.h; q.nm--; if(open) q.xold=true; }
            else { bool isnew= at==p.ub; int fresh=K-p.ub; if(isnew) q.ub++; if(at>=p.k) q.k++; q.h++; q.left--; u32 low=(1u<<at)-1, high=~(low*2+1)&0xffff;
                if(open){ S1=CE&high; S2=CE&low; x2=r-1; if(isnew&&fresh<2) S1&=~NEWC; if(isnew) S1&=NEWC; }
                else if(at<p.k) S1=CE; else { S1=CE&low; S2=CE&high; S3=CE&(1u<<at); x2=r+1; x3=p.k-p.h+1; if(isnew){ S2=CE&NEWC; S3=CE&NEWC; if(fresh<2) S2=0; } } }
            if(q.left<0||(open&&q.left<q.hold)) return; LS o; Out d; bool ope= r!=0&&r!=MK; u32 C2,E2; const int rm=q.left+(open?1:0);
            auto mv=[&](u32 S){ return ope? ((S&FIX)|(moved(S&~FIX,at)&0x3fff)):S; };
            for(int i=0;i<l.n;i++){ const It&x=l.a[i]; u32 s=x.S&S1; if(s) go(x,r,mv(s),rm,o,d); s=x.S&S2; if(s) go(x,x2,mv(s),rm,o,d); s=x.S&S3; if(s) go(x,x3,1,rm,o,d); }
            C2=mv(C&(S1|S2)); E2=mv(E&(S1|S2))|(E&EDGE); if(C&S3) C2|=1; if(E&S3) E2|=1; bool n2=nw; settle(d,C2,E2,n2,o); if(!(C2|E2)) return; if(!open&&!C2){ ch[r]= E2&&n2?EPS:NONE; return; }
            if(open) roots(o,q.h+1,q.a+(q.xold?1:0),q.left+1,C2|E2,q.edge?LEAD:0); o.norm(); if(hopeless(open,q,o,C2,E2)) return; ch[r]=rec(open,q,o,C2,E2,n2); };
        if(p.h>0&&(!MARKS||p.a>0)&&(!open||p.hold>0)) next(0); if(p.h+(open?1:0)<W) for(int r=1;r<=cl+(p.ub<K);r++) next(r); if(MARKS&&p.a==0&&p.nm>0&&!(open&&p.xold)) next(MK);
        R=unite(R,make(ch)); }
    memo.put(a,b,R); return R; }
// leaves out the windows that contain a smaller one
static u32 filter(u32 r,int h,int a,int left,const LS&l){ if(r==NONE||r==EPS) return r; Pos p{h,a,0,0,0,false,0,0,false,false}; u64 x,y; keyof(3,p,l,r&0xffff,r>>16,false,x,y); u32 R; if(memo.find(x,y,R)) return R; u32 ch[16]={0};
    for(int j=0;j<16;j++){ u32 c=child(r,j); if(c==NONE) continue; LS o; Out d; for(int i=0;i<l.n;i++) go(l.a[i],j,1,98,o,d); if(d.dl|d.doo) continue; if(c==EPS){ ch[j]=EPS; // a window that ends here and starts later is found by the lists only
                continue; } int h2=h,a2=a; if(j==0){ h2--; if(MARKS) a2--; } else if(j==MK) a2=h2; else h2++; roots(o,h2,a2,98,1,0); o.norm(); ch[j]=filter(c,h2,a2,left,o); }
    R=make(ch); memo.put(x,y,R); return R; }
static map<u32,double> cmemo; static double count_(u32 n){ if(n==NONE) return 0; if(n==EPS) return 1; auto it=cmemo.find(n); if(it!=cmemo.end()) return it->second; double s=0; int c=P[n]>>24; for(int k=1;k<=c;k++) s+=count_(P[n+k]); return cmemo[n]=s; }
static void show(u32 n,int o,int a,int lim,vector<int>&w,int&left){ if(n==NONE||left<=0) return; if(n==EPS){ left--; // decode
        string s; vector<int> L; int u=o; vector<int> q; for(int i=0;i<o;i++){ q.push_back(i); s+=char('A'+i); if(MARKS&&i==a-1&&a<o) s+="'"; } vector<int> cl; if(MARKS&&a==o&&o) s+="'"; s+='['; for(int j:w){ if(j==0){ int c=q[0]; q.erase(q.begin()); s+=char('a'+c); cl.insert(cl.begin(),c); } else if(j==MK) s+='|'; else { int c; if(j<=(int)cl.size()){ c=cl[j-1]; cl.erase(cl.begin()+j-1); } else c=u++; q.push_back(c); s+=char('A'+c);} } s+=']'; for(int c:q) s+=char('a'+c); printf("  %s\n",s.c_str()); return; }
    for(int j=0;j<16;j++){ u32 c=child(n,j); if(c==NONE) continue; int co=j==MK?0:1; if(leastn(c)+co>lim) continue; w.push_back(j); show(c,o,a,lim-co,w,left); w.pop_back(); } }
static FILE*DF=nullptr; static void dump(u32 n,int o,int a,int rd,vector<int>&w){ if(n==NONE) return; if(n==EPS){ fprintf(DF,"%d %d %d ",rd,o,a); for(int j:w) fputc(j==MK?'|':'0'+j,DF); fputc('.',DF); fputc('\n',DF); return; } for(int j=0;j<16;j++){ u32 c=child(n,j); if(c==NONE) continue; w.push_back(j); dump(c,o,a,rd,w); w.pop_back(); } }
int main(int argc,char**argv){ W=atoi(argv[1]); K=atoi(argv[2]); SMAX=atoi(argv[3]); int from=0,sh=-1,mb=20; for(int i=4;i<argc;i++){ string a=argv[i]; auto v=[&](const char*n){ return a.rfind(n,0)==0?atoi(a.c_str()+strlen(n)):-1; }; if(v("marks=")>=0) MARKS=v("marks="); if(v("points=")>=0) NM=v("points="); if(v("from=")>=0) from=v("from="); if(v("show=")>=0) sh=v("show="); if(v("memo=")>=0) mb=v("memo="); if(a.rfind("dump=",0)==0) DF=fopen(a.c_str()+5,"w"); }
    P=room<u32>(1ull<<32); rehash(22); umemo.start(18); if(NM>60) NM=MARKS?12:0; int goal=-1;
    // windows known at the start: none. Round 1 finds the immediate wins
    int lim=SMAX; for(int s=from?from:lim;s<=lim;s++){ SMAX=s; bool first=true; if(s==(from?from:lim)) {} // all windows count as new for the larger limit
        for(int rd=1;;rd++){ double t0=now(); memo.start(mb); all_= first; sits=0; LE=99; for(auto&x:T) for(u32 n:x) LE=min(LE,leastn(n)); for(auto&x:N) for(u32 n:x) LE=min(LE,leastn(n));
            if(rd==1&&LE==99) LE=0;
            static u32 R[12][12]; for(int o=0;o<W;o++) for(int a=0;a<=(MARKS?o:0);a++){ LS l; roots(l,o,a,98,1,LEAD); l.norm(); Pos p{o,a,o,SMAX,NM,true,0,0,false,false}; R[o][a]=pre(p,l); }
            u64 s1=sits; static u32 U[12][12],T2[12][12]; for(int o=0;o<=W;o++) for(int a=0;a<=(MARKS?o:0);a++) U[o][a]=unite(unite(T[o][a],N[o][a]),o<W?R[o][a]:NONE);
            static u32 To[12][12]; memcpy(To,T,sizeof T); u32 Tn[12][12]; for(int o=0;o<=W;o++) for(int a=0;a<=(MARKS?o:0);a++) Tn[o][a]=unite(T[o][a],N[o][a]); memcpy(T,U,sizeof T); memset(N,0,sizeof N); memo.start(mb);
            for(int o=0;o<W;o++) for(int a=0;a<=(MARKS?o:0);a++){ LS l; T2[o][a]=filter(U[o][a],o,a,98,l); }
            double c=0,cn=0; bool any=false; cmemo.clear(); for(int o=0;o<W;o++) for(int a=0;a<=(MARKS?o:0);a++){ N[o][a]=minus_(T2[o][a],Tn[o][a]); T[o][a]=minus_(T2[o][a],N[o][a]); if(N[o][a]!=NONE) any=true; c+=count_(T2[o][a]); cn+=count_(N[o][a]); }
            if(DF) for(int o=0;o<W;o++) for(int a=0;a<=(MARKS?o:0);a++){ vector<int> w; dump(N[o][a],o,a,rd,w); } struct rusage ru; getrusage(RUSAGE_SELF,&ru); printf("limit %d round %d: %.0f new, %.0f in all, %llu situations, %u words of nodes, %.1f s, %.2f GB\n",s,rd,cn,c,(unsigned long long)s1,top_,now(),ru.ru_maxrss/1048576.0); fflush(stdout); (void)t0; first=false;
            // is a row of points alone won?
            u32 e=unite(T[0][0],N[0][0]); int k=0; for(;e!=NONE&&e!=EPS;k++) e=child(e,MK); if(e==EPS){ goal=k; }
            if(goal>=0&&(!MARKS||true)){ if(!MARKS){ printf("WON at limit %d\n",s); break; } }
            if(!any) break; if(umemo.used>1u<<26) umemo.start(18); }
        if(goal>=0){ printf("cliques of %d, %d colours, limit %d: WON%s\n",W,K,s,MARKS?(" with "+to_string(goal)+" points").c_str():""); break; } printf("cliques of %d, %d colours, limit %d: lost\n",W,K,s); }
    if(DF) fclose(DF); if(sh>=0) for(int o=0;o<W;o++) for(int a=0;a<=(MARKS?o:0);a++){ vector<int> w; int left=400; show(unite(T[o][a],N[o][a]),o,a,sh,w,left); }
}
