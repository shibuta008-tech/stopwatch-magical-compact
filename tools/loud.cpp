#include <cstdio>
#include <vector>
#include <complex>
#include <algorithm>
#include "changer.h"
static changer::Changer c;static std::vector<float>h(640);
static double A(double f){double f2=f*f;return 1.2589*(12194.*12194*f2*f2)/((f2+20.6*20.6)*sqrt((f2+107.7*107.7)*(f2+737.9*737.9))*(f2+12194.*12194));}
int main(int,char**v){FILE*f=fopen(v[1],"rb");if(fread(h.data(),4,640,f)!=640)return 1;const int B=64;const double SR=44643;
printf("speaker->mic response dB:");for(double hz:{150.,250.,350.,500.,700.,1000.,1400.,2000.,2800.,4000.,5600.,8000.}){std::complex<double>z=0;for(int k=0;k<640;k++)z+=(double)h[k]*std::polar(1.,-2*M_PI*hz*k/SR);printf(" %.0f:%.0f",hz,20*log10(std::abs(z)));}printf("\n");
for(float lev:{.004f,.012f,.04f})for(float hz:{120.f,210.f}){printf("level %.3f voice %.0f Hz | shift: loudness dB(A at mic), peak out\n",lev,hz);
for(float sh:{-12.f,-9.f,-6.f,-4.f,-3.f,3.f,6.f,9.f,12.f}){c=changer::Changer();c.begin(SR);float z[B]={},y[B],x[B];while(c.learning())c.run(z,z,y,0,1);
struct F{float a=0,b=0;float run(float p,float fr,float bw){float r=expf(-M_PI*bw/44643),o=p*(1-r)+2*r*cosf(2*M_PI*fr/44643)*a-r*r*b;b=a;a=o;return o;}}fm[4];
float ph=0,gl=0;std::vector<float>o;for(int b=0;b<1200;b++){float mx=0;(void)mx;
for(int i=0;i<B;i++){ph+=(hz+hz*.1f*sinf(b*.01f))/SR;float p=0;if(ph>=1){ph-=1;p=1;}gl=.93f*gl+p;float t=(b/170)%3;const float V[3][4]={{750,1150,2500,3500},{300,2200,3000,3700},{450,900,2400,3400}};
float s=0;const float g[4]={1,.7f,.4f,.25f};for(int k=0;k<4;k++)s+=(k&1?-1:1)*g[k]*fm[k].run(gl,V[(int)t][k],80+40*k)*V[(int)t][k]/500;x[i]=s*lev*.55f;}
c.run(x,z,y,sh,2);if(b>250)o.insert(o.end(),y,y+B);}
float pk=0;for(float q:o)pk=std::max(pk,fabsf(q));
// spectrum by blocks
const int N=2048;double sum=0;int cnt=0;for(size_t st=0;st+N<o.size();st+=N*4){for(int k=5;k<N/4;k++){std::complex<double>zz=0;double w0=2*M_PI*k/N;std::complex<double>r=std::polar(1.,-w0),e=1;for(int i=0;i<N;i++){zz+=o[st+i]*(.5-.5*cos(2*M_PI*i/N))*e;e*=r;}
std::complex<double>H=0,e2=1;for(int i=0;i<640;i++){H+=(double)h[i]*e2;e2*=r;}sum+=std::norm(zz)*std::norm(H)*pow(A(k*SR/N),2);}cnt++;}
printf("  %+.0f: %.1f (pk %.2f)",sh,10*log10(sum/cnt/N/N)+60,pk);}printf("\n");}}
