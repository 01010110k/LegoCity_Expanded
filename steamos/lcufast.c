// lcufast.dll - speeds up 3Dmigoto's ShaderFixes lookups under Proton (for LegoCity Expanded).
// Loaded by 3Dmigoto through "proxy_d3d11" in d3dx.ini. Passes the D3D11 entry points to the system d3d11.dll and
// answers "no such file" for ShaderFixes names that are not in the folder, without touching the disk.
#include <windows.h>
#include <stdio.h>
#include <wchar.h>
#include <stdint.h>
#define CAP 65536u
static uint64_t g_set[CAP]; static unsigned g_n; static SRWLOCK g_lk = SRWLOCK_INIT;
static wchar_t g_dir[MAX_PATH]; static volatile LONG g_miss;
typedef HANDLE (WINAPI *CF)(LPCWSTR,DWORD,DWORD,LPSECURITY_ATTRIBUTES,DWORD,DWORD,HANDLE);
static CF g_cf;
static void Say(const char *s){
  wchar_t p[MAX_PATH+16]; swprintf(p,MAX_PATH+16,L"%ls\\lcufast.log",g_dir);
  HANDLE h=CreateFileW(p,FILE_APPEND_DATA,FILE_SHARE_READ,0,OPEN_ALWAYS,0,0); DWORD w;
  if(h!=INVALID_HANDLE_VALUE){ WriteFile(h,s,(DWORD)strlen(s),&w,0); CloseHandle(h);} }
static uint64_t H(const wchar_t *s){ uint64_t h=1469598103934665603ull; for(;*s;s++){ wchar_t c=*s; if(c>='A'&&c<='Z')c+=32; h=(h^c)*1099511628211ull; } return h?h:1; }
static void Add(uint64_t h){ unsigned i=(unsigned)(h^(h>>32))&(CAP-1); while(g_set[i]&&g_set[i]!=h) i=(i+1)&(CAP-1); if(!g_set[i]&&g_n<CAP*3/4){ g_set[i]=h; g_n++; } }
static int Has(uint64_t h){ unsigned i=(unsigned)(h^(h>>32))&(CAP-1); while(g_set[i]){ if(g_set[i]==h) return 1; i=(i+1)&(CAP-1);} return 0; }
static const wchar_t *Name(const wchar_t *p){   // the file name when p is <...>\ShaderFixes\<name>
  const wchar_t *b=0,*q; for(q=p;*q;q++) if(*q=='\\'||*q=='/') b=q;
  if(!b||b-p<11||_wcsnicmp(b-11,L"ShaderFixes",11)) return 0;
  if(b-p>11&&b[-12]!='\\'&&b[-12]!='/') return 0;
  for(q=b+1;*q;q++) if(*q=='?'||*q=='*'||*q==':') return 0;
  return b[1]?b+1:0; }
static HANDLE WINAPI MyCreateFileW(LPCWSTR p,DWORD a,DWORD s,LPSECURITY_ATTRIBUTES sa,DWORD d,DWORD f,HANDLE t){
  const wchar_t *n=p?Name(p):0;
  if(n){ uint64_t h=H(n);
    if(d==OPEN_EXISTING&&!(a&GENERIC_WRITE)){
      AcquireSRWLockShared(&g_lk); int has=Has(h); ReleaseSRWLockShared(&g_lk);
      if(!has){ LONG m=InterlockedIncrement(&g_miss); if(m%10000==0){ char b[64]; sprintf(b,"lookups skipped: %ld\r\n",m); Say(b);} SetLastError(ERROR_FILE_NOT_FOUND); return INVALID_HANDLE_VALUE; }
    } else { AcquireSRWLockExclusive(&g_lk); Add(h); ReleaseSRWLockExclusive(&g_lk); } }
  return g_cf(p,a,s,sa,d,f,t); }
static int Scan(void){ wchar_t p[MAX_PATH+32]; WIN32_FIND_DATAW fd; swprintf(p,MAX_PATH+32,L"%ls\\ShaderFixes\\*",g_dir);
  HANDLE h=FindFirstFileExW(p,FindExInfoBasic,&fd,FindExSearchNameMatch,0,0); if(h==INVALID_HANDLE_VALUE) return 0;
  do Add(H(fd.cFileName)); while(FindNextFileW(h,&fd)); DWORD e=GetLastError(); FindClose(h); return e==ERROR_NO_MORE_FILES&&g_n<CAP*3/4; }
static int Hook(HMODULE m){ uint8_t *b=(uint8_t*)m; IMAGE_NT_HEADERS64 *nt=(void*)(b+((IMAGE_DOS_HEADER*)b)->e_lfanew);
  IMAGE_IMPORT_DESCRIPTOR *i=(void*)(b+nt->OptionalHeader.DataDirectory[1].VirtualAddress);
  for(;i->Name;i++){ if(_stricmp((char*)b+i->Name,"KERNEL32.dll")) continue;
    IMAGE_THUNK_DATA64 *o=(void*)(b+i->OriginalFirstThunk),*t=(void*)(b+i->FirstThunk);
    for(;o->u1.AddressOfData;o++,t++) if(!IMAGE_SNAP_BY_ORDINAL64(o->u1.Ordinal)&&!strcmp((char*)((IMAGE_IMPORT_BY_NAME*)(b+o->u1.AddressOfData))->Name,"CreateFileW")){
      DWORD old; if(!VirtualProtect(&t->u1.Function,8,PAGE_READWRITE,&old)) return 0;
      g_cf=(CF)t->u1.Function; InterlockedExchangePointer((void**)&t->u1.Function,(void*)MyCreateFileW); VirtualProtect(&t->u1.Function,8,old,&old); return 1; } }
  return 0; }
static HMODULE g_wrap;
static FARPROC Real(const char *n){ static HMODULE r; 
  if(!r){ HMODULE m=LoadLibraryExW(L"original_d3d11.dll",0,0); if(!m||m==g_wrap){ wchar_t p[MAX_PATH+16]; GetSystemDirectoryW(p,MAX_PATH); wcscat(p,L"\\d3d11.dll"); m=LoadLibraryExW(p,0,0); }
  if(m&&m!=g_wrap) r=m; else { Say("ERROR: system d3d11.dll not found\r\n"); return 0; } }
  return GetProcAddress(r,n); }
typedef uintptr_t U;
#define X __declspec(dllexport) HRESULT WINAPI
X D3D11CreateDevice(U a,U b,U c,U d,U e,U f,U g,U h,U i,U j){ static HRESULT(WINAPI*p)(U,U,U,U,U,U,U,U,U,U); if(!p)p=(void*)Real("D3D11CreateDevice"); return p?p(a,b,c,d,e,f,g,h,i,j):E_FAIL; }
X D3D11CreateDeviceAndSwapChain(U a,U b,U c,U d,U e,U f,U g,U h,U i,U j,U k,U l){ static HRESULT(WINAPI*p)(U,U,U,U,U,U,U,U,U,U,U,U); if(!p)p=(void*)Real("D3D11CreateDeviceAndSwapChain"); return p?p(a,b,c,d,e,f,g,h,i,j,k,l):E_FAIL; }
X D3D11CoreCreateDevice(U a,U b,U c,U d,U e,U f){ static HRESULT(WINAPI*p)(U,U,U,U,U,U); if(!p)p=(void*)Real("D3D11CoreCreateDevice"); return p?p(a,b,c,d,e,f):E_FAIL; }
X D3D11On12CreateDevice(U a,U b,U c,U d,U e,U f,U g,U h,U i,U j){ static HRESULT(WINAPI*p)(U,U,U,U,U,U,U,U,U,U); if(!p)p=(void*)Real("D3D11On12CreateDevice"); return p?p(a,b,c,d,e,f,g,h,i,j):E_FAIL; }
BOOL WINAPI DllMain(HINSTANCE me,DWORD why,LPVOID r){
  if(why==DLL_PROCESS_ATTACH){ DisableThreadLibraryCalls(me);
    GetModuleFileNameW(me,g_dir,MAX_PATH); wchar_t *s=wcsrchr(g_dir,'\\'); if(s)*s=0;
    wchar_t p[MAX_PATH+16]; swprintf(p,MAX_PATH+16,L"%ls\\d3d11.dll",g_dir); g_wrap=GetModuleHandleW(p);
    wcscat(wcscpy(p,g_dir),L"\\lcufast.log"); DeleteFileW(p);
    int sc=Scan(), hk=sc&&g_wrap&&Hook(g_wrap); char b[96]; sprintf(b,"names %u, scan %d, wrapper %d, hook %d\r\n",g_n,sc,g_wrap!=0,hk); Say(b); }
  return TRUE; }
