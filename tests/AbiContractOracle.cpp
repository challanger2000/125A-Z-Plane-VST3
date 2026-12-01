#include "native/DirectABI.h"
#include <iostream>
const char* name(unsigned){return "test";}
int prepare(void*,double,const ZPControls*){return 1;}
int process(void*,float*,float*,unsigned,const ZPControls*){return 1;}
double response(const ZPControls*,double,double){return 1.;}
int main(){
 const ZPApi valid{zpVersion,sizeof(ZPApi),64,64,name,prepare,process,response};
 unsigned n=0,fail=0;
 auto check=[&](const ZPApi* a,bool expected){++n;if(zpNative::compatible(a)!=expected)++fail;};
 check(&valid,true);check(nullptr,false);
 auto a=valid;a.version=zpVersion-1;check(&a,false);
 a=valid;a.version=zpVersion+1;check(&a,false);
 a=valid;a.size--;check(&a,false);
 a=valid;a.stateBytes=0;check(&a,false);
 a=valid;a.stateBytes=zpStateCapacity+1;check(&a,false);
 a=valid;a.alignment=0;check(&a,false);
 a=valid;a.alignment=3;check(&a,false);
 a=valid;a.name=nullptr;check(&a,false);
 a=valid;a.prepare=nullptr;check(&a,false);
 a=valid;a.process=nullptr;check(&a,false);
 a=valid;a.response=nullptr;check(&a,false);
 std::cout<<"ABI contract: "<<n<<" checks, "<<fail<<" failures\n";return fail?1:0;
}
