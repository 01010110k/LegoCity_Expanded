// cabinet.dll replacement for Setup.exe: only the 3 Compression API decompressor calls (LZMS), via wimlib (LGPL)
#include <windows.h>
#include <stdint.h>
#include <string.h>
#include "wimlib/decompressor_ops.h"
extern const struct decompressor_ops lzms_decompressor_ops;
struct D { void *d; size_t bs; };
__declspec(dllexport) BOOL WINAPI CreateDecompressor_(DWORD alg, void *a, struct D **h){
  if((alg&0xffff)!=5) return FALSE;
  *h=HeapAlloc(GetProcessHeap(),8,sizeof(struct D)); return *h!=NULL; }
__declspec(dllexport) BOOL WINAPI CloseDecompressor_(struct D *h){
  if(h->d) lzms_decompressor_ops.free_decompressor(h->d); return HeapFree(GetProcessHeap(),0,h); }
__declspec(dllexport) BOOL WINAPI Decompress_(struct D *h,const uint8_t*s,SIZE_T n,uint8_t*o,SIZE_T cap,SIZE_T*got){
  uint64_t raw,bs; uint32_t m; 
  if(n<24) return FALSE; memcpy(&m,s,4); memcpy(&raw,s+8,8); memcpy(&bs,s+16,8);
  if(m!=0xC0E5510A||s[7]!=5||!bs||bs>(1u<<30)) return FALSE;
  if(got)*got=raw; if(raw>cap) return FALSE;
  if(h->d&&h->bs!=bs){ lzms_decompressor_ops.free_decompressor(h->d); h->d=NULL; }
  if(!h->d){ if(lzms_decompressor_ops.create_decompressor(bs,&h->d)){h->d=NULL;return FALSE;} h->bs=bs; }
  SIZE_T p=s[4]; uint64_t q=0;
  while(q<raw){ uint32_t c; if(n-p<4) return FALSE; memcpy(&c,s+p,4); p+=4; if(c>n-p) return FALSE;
    size_t u=raw-q<bs?raw-q:bs;
    if(c==u) memcpy(o+q,s+p,u);
    else if(lzms_decompressor_ops.decompress(s+p,c,o+q,u,h->d)) return FALSE;
    p+=c; q+=u; }
  return TRUE; }
