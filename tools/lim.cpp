#include <cstdio>
#include <vector>
#include <algorithm>
#include "changer.h"
static changer::Changer c;
static std::vector<float> h(640);
// does it ring? moved: the way changes after learning (a hand comes near); bend: the speaker's distortion
static bool rings(float sh,float vol,bool cancel,float moved,float bend){const int B=64;const float SR=44643;
c=changer::Changer();c.begin(SR);c.ear.echoOff=!cancel;std::vector<float>sent(2048,0.f);uint32_t r=7;float ph=0,a1=0,a2=0;double af=0,sp=0,vo=0;int na=0;
std::vector<float>g=h;uint32_t q=3;for(int k=200;k<640;k++){q=q*1664525u+1013904223u;g[k]=h[k]+moved*((int32_t)q/2147483648.f)*.07f*expf(-(k-200)/50.f);}
for(int b=0;b<4600;b++){float m[B],y[B];const long n=sent.size();bool talk=b>1500&&b<3600&&(b/120)%3;const auto&w=b<1500?h:g;
for(int i=0;i<B;i++){r=r*1664525u+1013904223u;float e=0;for(int k=190;k<450;k++){float s=sent[n-B+i-k];e+=w[k]*(s-bend*s*fabsf(s));}
ph+=(130+20*sinf(b*.01f))/SR;float p=0;if(ph>=1){ph-=1;p=1;}float y0=p+1.93f*a1-.95f*a2;a2=a1;a1=y0;m[i]=std::max(-1.f,std::min(1.f,e+(talk?.02f*.12f*y0:0)+.0003f*((int32_t)r/2147483648.f)));}
c.run(m,&sent[n-B],y,sh,vol);sent.insert(sent.end(),y,y+B);
if(b>1900&&b<3600&&(b/120)%3==0&&b%120>70)for(float z:y){sp+=z*z;na++;}}
(void)af;(void)vo;return sqrt(sp/na)>.02;}
int main(int,char**v){FILE*f=fopen(v[1],"rb");if(fread(h.data(),4,640,f)!=640)return 1;
struct{const char*n;bool on;float mv,bd;}C[]={{"no canceller",0,0,0},{"canceller",1,0,.3},{"moved",1,.5,.3},{"moved, distorting",1,1,1.0}};
for(auto&k:C){printf("%-18s",k.n);for(float sh:{-8.f,-5.f,-3.f,-2.f,-1.f,-.5f,0.f,.5f,1.f,2.f,3.f,5.f,8.f}){float db=-24;for(;db<24;db+=3)if(rings(sh,2*powf(10,db/20),k.on,k.mv,k.bd))break;printf(" %+.1f:%+3.0f",sh,db);}printf("\n");fflush(stdout);}}
