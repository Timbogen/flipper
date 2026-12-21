// Small orthographic studio renderer for the CAD previews. Inputs are
// triangles in millimetres, material indices, and a 600 x 1600 grayscale frame.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>
using namespace std;

struct V {
    float x,y,z;
    float operator[](int i) const {return i==0?x:i==1?y:z;}
    V operator+(V v)const{return {x+v.x,y+v.y,z+v.z};}
    V operator-(V v)const{return {x-v.x,y-v.y,z-v.z};}
    V operator*(float f)const{return {x*f,y*f,z*f};}
    float dot(V v)const{return x*v.x+y*v.y+z*v.z;}
    V cross(V v)const{return {y*v.z-z*v.y,z*v.x-x*v.z,x*v.y-y*v.x};}
    V unit()const{return *this*(1/sqrtf(dot(*this)));}
};
struct Tri {V a,b,c; float mat;};
struct Bounds {
    V lo{1e6,1e6,1e6},hi{-1e6,-1e6,-1e6};
    void add(V p){
        lo={min(lo.x,p.x),min(lo.y,p.y),min(lo.z,p.z)};
        hi={max(hi.x,p.x),max(hi.y,p.y),max(hi.z,p.z)};
    }
    bool hit(V p,V inv,float maxT)const{
        float t=0;
        for(int i=0;i<3;i++){
            float a=(lo[i]-p[i])*inv[i], b=(hi[i]-p[i])*inv[i];
            t=max(t,min(a,b)); maxT=min(maxT,max(a,b));
        }
        return maxT>=t;
    }
};
struct Node {Bounds box; int start,end,left=-1,right=-1;};
vector<Tri> mesh;
vector<Node> tree;
int build(int start,int end){
    int id=tree.size();
    tree.push_back({});
    Node &n=tree[id];
    n.start=start;n.end=end;
    for(int i=start;i<end;i++){
        auto &t=mesh[i];
        n.box.add(t.a);n.box.add(t.b);n.box.add(t.c);
    }
    if(end-start>6){
        V d=n.box.hi-n.box.lo;
        int k=d.x>d.y?0:1;
        if(d.z>d[k])k=2;
        int mid=(start+end)/2;
        nth_element(mesh.begin()+start,mesh.begin()+mid,mesh.begin()+end,
            [k](const Tri&a,const Tri&b){return (a.a+a.b+a.c)[k]<(b.a+b.b+b.c)[k];});
        n.left=build(start,mid);n.right=build(mid,end);
    }
    return id;
}
int trace(V p,V dir,float &dist){
    V inv={1/dir.x,1/dir.y,1/dir.z};
    int stack[64]={0},sp=1,best=-1;
    while(sp){
        const auto &n=tree[stack[--sp]];
        if(!n.box.hit(p,inv,dist))continue;
        if(n.left>=0){stack[sp++]=n.left;stack[sp++]=n.right;continue;}
        for(int j=n.start;j<n.end;j++){
            auto &t=mesh[j];
            V e=t.b-t.a,f=t.c-t.a,h=dir.cross(f),v=p-t.a;
            float det=e.dot(h);
            if(fabsf(det)<1e-9)continue;
            float u=v.dot(h)/det;
            if(u<0||u>1)continue;
            V q=v.cross(e);
            float w=dir.dot(q)/det;
            if(w<0||u+w>1)continue;
            float s=f.dot(q)/det;
            if(s>.001f&&s<dist){dist=s;best=j;}
        }
    }
    return best;
}
thread_local unsigned seed;
float rnd(){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return (seed>>8)/16777216.f;}
unsigned char frame[1600][600];
Bounds panel;
V view;
bool exploded;
V shade(V p,float &shadow){
    float t=3000;
    int i=trace(p,view*(-1),t);
    V n={0,0,1};
    int mat=-1;
    if(i<0){
        p=p-view*((p.z+(exploded?40:0))/view.z);
    }else{
        p=p-view*t;
        const auto &tri=mesh[i];
        mat=int(tri.mat);
        n=(tri.b-tri.a).cross(tri.c-tri.a).unit();
        if(n.dot(view)<0)n=n*(-1);
    }
    if(mat==7){
        V size=panel.hi-panel.lo, uv=p-panel.lo;
        float lum=frame[clamp(int(1600*(1-uv.y/size.y)),0,1599)][clamp(int(600*uv.x/size.x),0,599)]/255.f;
        return V{9,14,20}+V{243,240,235}*lum;
    }
    V base[]={{54,58,65},{26,29,34},{18,22,28},{240,242,241},{181,191,202},{225,167,77},{24,116,88},{0,0,0},{222,35,32}};
    V color=mat<0?V{231,235,240}:base[mat];
    V light=V{-.55f,-.5f,1}.unit(),fill=V{.75f,.6f,.45f}.unit();
    float diffuse=.57f+.38f*max(0.f,n.dot(light))+.26f*max(0.f,n.dot(fill));
    V r=n*(2*n.dot(view))-view;
    float spec=powf(max(0.f,r.dot(light)),9)*21+powf(max(0.f,r.dot(fill)),6)*30;
    if(mat==4||mat==5)spec*=2;
    if(mat<0){diffuse=.995f;spec=0;}
    // Cosine-weighted ambient occlusion and soft contact shadows.
    float z=2*rnd()-1, a=6.283185f*rnd(),rad=sqrtf(1-z*z);
    V ray=(n+V{rad*cosf(a),rad*sinf(a),z}).unit();
    float reach=mat<0?190:65;
    float occ=trace(p+n*.02f,ray,reach)<0?0:expf(-reach/(mat<0?66:34));
    shadow+=occ;
    return color*diffuse+V{1,1,1}*spec;
}
int main(int argc,char**argv){
    if(argc!=6)return 1;
    int w=atoi(argv[1]),h=atoi(argv[2]),count=atoi(argv[3]),samples=atoi(argv[5]);
    int camera=atoi(argv[4]);
    exploded=camera==1;
    mesh.resize(count);tree.reserve(2*count);
    if(fread(mesh.data(),sizeof(Tri),count,stdin)!=count||fread(frame,1,sizeof frame,stdin)!=sizeof frame)return 2;
    view=(exploded?V{1,-.46f,.52f}:V{.72f,-1,1.22f}).unit();
    if(camera==2)view=V{-.34f,1,.42f}.unit();
    if(camera==3)view=V{0,-.08f,1}.unit();
    V right=V{0,0,1}.cross(view).unit(),up=view.cross(right);
    Bounds bounds;
    for(auto &t:mesh)for(V p:{t.a,t.b,t.c}){
        bounds.add({right.dot(p),up.dot(p),0});
        if(t.mat==7)panel.add(p);
    }
    build(0,count);
    V mid=(bounds.hi+bounds.lo)*.5f,size=bounds.hi-bounds.lo;
    float scale=max(size.x/w,size.y/h)*1.13f;
    vector<unsigned char> pixels(w*h*4);
    atomic<int> row{0};
    auto worker=[&](){
        for(int y;(y=row++)<h;){
            seed=98761+y*2971;
            for(int x=0;x<w;x++){
                V sum{}; float shadow=0;
                for(int s=0;s<samples;s++){
                    V p=right*(mid.x+(x+rnd()-w*.5f)*scale)+up*(mid.y+(h*.5f-y-rnd())*scale)+view*1000;
                    sum=sum+shade(p,shadow);
                }
                for(int k=0;k<3;k++)pixels[(y*w+x)*4+k]=clamp(sum[k]/samples+.5f,0.f,255.f);
                pixels[(y*w+x)*4+3]=255*shadow/samples;
            }
        }
    };
    vector<thread> threads;
    for(unsigned i=0;i<max(1u,thread::hardware_concurrency());i++)threads.emplace_back(worker);
    for(auto &t:threads)t.join();
    fwrite(pixels.data(),1,pixels.size(),stdout);
}
