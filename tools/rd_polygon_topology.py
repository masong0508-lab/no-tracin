"""Triangulate the few concave native polygons without adding vertices.
Preserve original order and existing convex tessellation everywhere else."""
def cross(a,b,c):return (b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0])
def planar_projection(vertices,ix):
    v=[vertices[i] for i in ix];normal=[sum(v[i][(k+1)%3]*v[(i+1)%len(v)][(k+2)%3]-v[i][(k+2)%3]*v[(i+1)%len(v)][(k+1)%3] for i in range(len(v))) for k in range(3)]
    k=max(range(3),key=lambda j:abs(normal[j]));assert normal[k], 'degenerate source face'
    return [tuple(p[j] for j in range(3) if j!=k) for p in v]
def area(p):return sum(a[0]*b[1]-a[1]*b[0] for a,b in zip(p,p[1:]+p[:1]))
def tessellate(vertices,ix):
    n=len(ix)
    if n<4:return [ix]
    p=planar_projection(vertices,ix);orient=1 if area(p)>0 else -1
    if all(orient*cross(p[i-1],p[i],p[(i+1)%n])>=0 for i in range(n)):
        return [ix] if n<=4 else [[ix[0],ix[j],ix[j+1]] for j in range(1,n-1)]
    remaining=list(range(n));out=[]
    while len(remaining)>3:
        for i,b in enumerate(remaining):
            a,c=remaining[i-1],remaining[(i+1)%len(remaining)]
            if orient*cross(p[a],p[b],p[c])<=0:continue
            if any(all(orient*cross(p[u],p[v],p[t])>=0 for u,v in ((a,b),(b,c),(c,a))) for t in remaining if t not in (a,b,c)):continue
            out.append([a,b,c]);remaining.pop(i);break
        else:raise ValueError('native polygon has no valid ear')
    out.append(remaining)
    assert sum(area([p[i] for i in t]) for t in out)==area(p)
    assert all(orient*area([p[i] for i in t])>0 for t in out)
    return [[ix[i] for i in t] for t in out]
