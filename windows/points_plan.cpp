// Smallest plans out of a list of wins (dump= of col.cpp): ./best w K dump [start word like "||||"] [depth to print]
#include <bits/stdc++.h>
using namespace std; typedef unsigned long long u64; typedef unsigned int u32;
static int W,K; struct Win{ int o,a,rd; string w; double val=1e18; int p=-1,q=-1; vector<pair<int,int>> ch; }; static vector<Win> V; 
struct H{ size_t operator()(u64 x)const{ return x*0x9E3779B97F4A7C15ull>>7; } }; static unordered_map<u64,int,H> M;
static inline u64 step(u64 h,int c){ h^=c+1; h*=0x100000001b3ull; h^=h>>29; h*=0xbf58476d1ce4e5b9ull; return h^h>>32; }
static u64 start(int o,int a){ return step(step(1469598103934665603ull,o),a+20); }
static u64 key(const Win&x){ u64 h=start(x.o,x.a); for(char c:x.w) h=step(h,c); return h; }
struct Ex{ int n; int op[40]; int col[40]; vector<int> open0; int a0; }; // letters: op 1 open,0 close,2 mark; col
static void expand(const Win&x,Ex&e){ e.n=x.w.size(); e.open0.clear(); e.a0=x.a; vector<int> q,cl; for(int i=0;i<x.o;i++){ q.push_back(i); e.open0.push_back(i);} int u=x.o; for(int i=0;i<e.n;i++){ char c=x.w[i]; if(c=='|'){ e.op[i]=2; e.col[i]=-1; } else if(c=='0'){ e.op[i]=0; e.col[i]=q[0]; cl.insert(cl.begin(),q[0]); q.erase(q.begin()); } else { int r=c-'0'; int k; if(r<=(int)cl.size()){ k=cl[r-1]; cl.erase(cl.begin()+r-1);} else k=u++; e.op[i]=1; e.col[i]=k; q.push_back(k);} } }
static string text(const Win&x,int zp=-1,int zq=-1){ Ex e; expand(x,e); string s; for(size_t i=0;i<e.open0.size();i++){ s+=char('A'+e.open0[i]); if((int)i<x.a) s+="'"; } s+='['; vector<int> q=e.open0; for(int i=0;i<=e.n;i++){ if(i==zp) s+='Z'; if(i==zq) s+='z'; if(i==e.n) break; if(e.op[i]==2) s+='|'; else if(e.op[i]){ s+=char('A'+e.col[i]); q.push_back(e.col[i]); } else { s+=char('a'+e.col[i]); q.erase(q.begin()); } } s+=']'; for(int c:q) s+=char('a'+c); return s; }
int main(int argc,char**argv){ W=atoi(argv[1]); K=atoi(argv[2]); ifstream f(argv[3]); string st=argc>4?argv[4]:""; int dep=argc>5?atoi(argv[5]):99; Win x; while(f>>x.rd>>x.o>>x.a>>x.w){ x.w.pop_back(); V.push_back(x); } 
    for(size_t i=0;i<V.size();i++){ u64 k=key(V[i]); if(!M.count(k)) M[k]=i; }
    vector<int> ord(V.size()); iota(ord.begin(),ord.end(),0); stable_sort(ord.begin(),ord.end(),[](int a,int b){return V[a].rd<V[b].rd;}); long bad=0;
    for(int id:ord){ Win&w=V[id]; Ex e; expand(w,e); int n=e.n; vector<vector<int>> al(n+1); al[0]=e.open0; for(int i=0;i<n;i++){ al[i+1]=al[i]; if(e.op[i]==1) al[i+1].push_back(e.col[i]); else if(e.op[i]==0) al[i+1].erase(al[i+1].begin()); }
        int used=0; { for(int c:e.open0) used=max(used,c+1); for(int i=0;i<n;i++) used=max(used,e.col[i]+1); }
        for(int p=0;p<=n;p++){ if((int)al[p].size()>=W) continue; int older=al[p].size(),marks=0; u32 seen=0; for(int c:al[p]) seen|=1u<<c; for(int q=p;q<=n;q++){ if(q>p){ int l=q-1; if(e.op[l]==2) marks++; else if(e.op[l]==1) seen|=1u<<e.col[l]; else { if(older==0) break; older--; } if((int)al[q].size()>=W) break; if(marks>1) break; }
                if(older||marks!=1) continue; double sum=1; vector<pair<int,int>> ch; bool ok=true; for(int c=0;c<=used&&ok;c++){ if(c<used&&(seen>>c&1)) continue; if(c==used&&used>=K) continue;
                        // word with Z
                        int m=n+2; int op[44],col[44],k=0; for(int i=0;i<=n;i++){ if(i==p){ op[k]=1; col[k++]=c; } if(i==q){ op[k]=0; col[k++]=c; } if(i<n){ op[k]=e.op[i]; col[k++]=e.col[i]; } }
                        double bv=1e17; int bi=-1; vector<int> q0=e.open0; int a=e.a0; for(int i=0;i<=m;i++){ // window from place i
                            // only windows that hold an end of Z or have Z open
                            vector<int> qq=q0,cl; int aa=a; u64 h=start(qq.size(),aa); if(i<m||true){ for(int j=i;;j++){ if(j>i||i==m){ auto it=M.find(h); if(it!=M.end()&&V[it->second].rd<w.rd&&V[it->second].val<bv){ bv=V[it->second].val; bi=it->second; } } if(j>=m) break; if(op[j]==2){ h=step(h,'|'); } else if(op[j]==0){ int x=qq[0]; qq.erase(qq.begin()); cl.insert(cl.begin(),x); h=step(h,'0'); } else { int r=0; while(r<(int)cl.size()&&cl[r]!=col[j]) r++; if(r<(int)cl.size()) cl.erase(cl.begin()+r); qq.push_back(col[j]); h=step(h,'0'+r+1); } } }
                            if(i<m){ if(op[i]==2) a=q0.size(); else if(op[i]==0){ q0.erase(q0.begin()); a--; } else q0.push_back(col[i]); } }
                        if(bi<0) ok=false; else { sum+=bv; ch.push_back({c<used?c:-1,bi}); } }
                if(ok&&sum<w.val){ w.val=sum; w.p=p; w.q=q; w.ch=ch; } } }
        if(w.val>1e17) bad++; }
    printf("%zu windows, %ld without a plan\n",V.size(),bad);
    Win s; s.o=s.a=0; s.w=st; auto it=M.find(key(s)); if(it==M.end()){ puts("start is not in the list"); return 0; } printf("smallest tree: %.0f lines\n",V[it->second].val); set<int> seen; map<int,int> num; int cnt=0; { vector<int> stk={it->second}; set<int> S; while(!stk.empty()){ int i=stk.back(); stk.pop_back(); if(!S.insert(i).second) continue; for(auto&c:V[i].ch) stk.push_back(c.second); } printf("different positions in it: %zu\n",S.size()); }
    function<void(int,int,string)> pr=[&](int i,int d,string pre){ const Win&w=V[i]; bool old=seen.count(i); if(!old) num[i]=++cnt; printf("%*s%s%d: %s",2*d,"",pre.c_str(),num[i],text(w).c_str()); if(old){ puts("  (above)"); return; } seen.insert(i); printf("  ->  %s  (%.0f)\n",text(w,w.p,w.q).c_str(),w.val); if(d>=dep) return; for(auto&c:w.ch) pr(c.second,d+1,c.first<0?"new: ":string(1,char('A'+c.first))+": "); }; pr(it->second,0,"");
}
