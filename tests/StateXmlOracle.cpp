#include "StateXml.h"
#include <iostream>
#include <string>
#include <vector>
static std::string state(unsigned n,bool explicitTags=false){
 std::string s="<ZPlaneState>\n";
 for(unsigned i=0;i<n;++i)s+=" <PARAM id=\"p"+std::to_string(i)+"\" value=\"0\""+(explicitTags?"> </PARAM>\n":"/>\n");
 return s+"</ZPlaneState>";
}
int main(){unsigned checks=0,errors=0;auto check=[&](const std::string& s,bool expected,const char* why){++checks;if(zpStateXml::complete(s)!=expected){++errors;std::cerr<<"FAIL "<<why<<'\n';}};
 for(unsigned n=0;n<=80;++n)for(bool t:{false,true})check(state(n,t),n==54||n==56,"exact allowed element count");
 for(unsigned n:{54u,56u}){
  const auto s=state(n);check("\xef\xbb\xbf<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"+s+"\r\n\t ",true,"valid framing");
  for(const auto& suffix:std::vector<std::string>{"<ZPlaneState/>","garbage","<!--x-->",std::string("\0hidden",7)})check(s+suffix,false,"invalid suffix");
  for(size_t i=0;i<s.size();++i)check(s.substr(0,i),false,"truncated frame");
  auto bad=s;bad.replace(bad.find("value="),6,"id=");check(bad,false,"duplicate attribute");
  bad=s;bad.replace(bad.find("value=\"0\""),9,"value=\"&amp;\"");check(bad,false,"entity");
  bad=s;bad.insert(bad.find("</ZPlaneState>"),"<!--x-->");check(bad,false,"comment");
 }
 std::cout<<"State framing: "<<checks<<" checks, "<<errors<<" failures\n";return errors?1:0;}
