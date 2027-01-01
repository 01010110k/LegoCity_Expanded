#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <stdio.h>
int main(int c,char**v){ FILE*o=fopen(v[1],"w"); LARGE_INTEGER f,a,b; QueryPerformanceFrequency(&f);
 HMODULE m=LoadLibraryA("d3d11.dll"); PFN_D3D11_CREATE_DEVICE cd=(void*)GetProcAddress(m,"D3D11CreateDevice");
 pD3DCompile comp=(void*)GetProcAddress(LoadLibraryA("d3dcompiler_46.dll"),"D3DCompile");
 ID3D11Device*d=0; ID3D11DeviceContext*x=0; D3D_FEATURE_LEVEL l; HRESULT r=cd(0,D3D_DRIVER_TYPE_HARDWARE,0,0,0,0,D3D11_SDK_VERSION,&d,&l,&x);
 fprintf(o,"device %08lx level %x\n",r,l); fflush(o); if(FAILED(r)||!comp) return 1;
 static ID3DBlob*bl[300]; int n=0; for(int i=0;i<300;i++){ char s[200]; sprintf(s,"float4 main(float4 p:POSITION):SV_Position{return p*%d.5+%d;}",i+1,i*7); if(SUCCEEDED(comp(s,strlen(s),0,0,0,"main","vs_5_0",0,0,&bl[n],0)))n++; }
 QueryPerformanceCounter(&a); int ok=0; for(int i=0;i<n;i++){ ID3D11VertexShader*vs=0; if(SUCCEEDED(ID3D11Device_CreateVertexShader(d,ID3D10Blob_GetBufferPointer(bl[i]),ID3D10Blob_GetBufferSize(bl[i]),0,&vs)))ok++; }
 QueryPerformanceCounter(&b); fprintf(o,"compiled %d created %d in %.1f ms\n",n,ok,(b.QuadPart-a.QuadPart)*1000.0/f.QuadPart); fclose(o); ExitProcess(0); }
