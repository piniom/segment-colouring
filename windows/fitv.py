# fits the odds of a win from the features of goal.cpp; usage: fitv.py data.txt [out.txt]
import numpy as np, sys
a=np.loadtxt(sys.argv[1],dtype=np.float32); y=a[:,0].astype(np.float64); X=a[:,1:].astype(np.float64); keep=X.std(0)>0; keep[0]=True
n=len(y); idx=np.random.RandomState(1).permutation(n); tr,te=idx[:n*4//5],idx[n*4//5:]
def fit(F,y,reg=1.0):
    b=np.zeros(F.shape[1])
    for it in range(40):
        p=1/(1+np.exp(-np.clip(F@b,-30,30))); g=F.T@(p-y)+reg*b; H=(F*(p*(1-p))[:,None]).T@F+reg*np.eye(len(b)); s=np.linalg.solve(H,g); b-=s
        if abs(s).max()<1e-6: break
    return b
def quality(s,y):
    o=np.argsort(-s); T=np.cumsum(y[o]); A=np.cumsum(1-y[o]); return " ".join("%g%%->%.0f%%"%(100*f,100*T[min(len(T)-1,np.searchsorted(A/A[-1],f))]/T[-1]) for f in (.001,.003,.01,.03,.1,.3))
def loss(s,y): p=1/(1+np.exp(-s)); return -(y*np.log(p+1e-12)+(1-y)*np.log(1-p+1e-12)).mean()
old=-3.38+1.46*X[:,1]+0.98*X[:,2]+0.07*X[:,3]-0.71*X[:,4]+0.93*X[:,5]+5.5*(X[:,12]-1)-3.71*X[:,13]*4
print("base rate %.3f, old guess: loss %.4f, %s"%(y.mean(),loss(old[te],y[te]),quality(old[te],y[te])))
mu,sd=X[:,1:].mean(0),X[:,1:].std(0)+1e-9; Z=np.concatenate([np.ones((n,1)),(X[:,1:]-mu)/sd],1)
b=fit(Z[tr],y[tr]); s=Z@b; print("linear: loss %.4f, %s"%(loss(s[te],y[te]),quality(s[te],y[te]))); print(" weights",b.round(2))
k=Z.shape[1]; cols=[i for i in range(1,k) if keep[i]]; Q=np.concatenate([Z]+[Z[:,[i]]*Z[:,[j]] for i in cols for j in cols if i<=j],1); bq=fit(Q[tr],y[tr],3.0); s=Q@bq; print("quadratic: loss %.4f, %s"%(loss(s[te],y[te]),quality(s[te],y[te])))
m=X[:,12]*10
for lo,hi in ((8,10),(11,12),(13,14),(15,16),(17,18),(19,26)):
    t=te[(m[te]>=lo)&(m[te]<=hi)]
    if len(t)>50 and y[t].sum()>5: print(" %d-%d: %d positions, %.2f%% wins, old %s | quad %s"%(lo,hi,len(t),100*y[t].mean(),quality(old[t],y[t]),quality(s[t],y[t])))
if len(sys.argv)>2:
    # number of features, means, deviations, used features, weights: 1, all features, products of the used ones (i <= j)
    np.savetxt(sys.argv[2],np.concatenate([[k-1],mu,sd,[len(cols)],cols,bq]))
