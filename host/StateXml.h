#pragma once
#include <string_view>
// Strict framing for legacy 54-PARAM and current 56-PARAM states. No hidden terminators,
// unconsumed second roots, DTD, processing instructions or comments.
namespace zpStateXml {
inline constexpr unsigned legacyCount=54, currentCount=56;
struct Cursor {
 std::string_view rest;
 static constexpr bool space(char c)noexcept{return c==' '||c=='\t'||c=='\n'||c=='\r';}
 void ws()noexcept{while(!rest.empty()&&space(rest.front()))rest.remove_prefix(1);}
 bool take(std::string_view s)noexcept{if(rest.substr(0,s.size())!=s)return false;rest.remove_prefix(s.size());return true;}
 bool attr(std::string_view& key)noexcept{
  if(take("id"))key="id";else if(take("value"))key="value";else return false;
  ws();if(!take("="))return false;ws();
  if(rest.empty()||(rest.front()!='\"'&&rest.front()!='\''))return false;
  const char quote=rest.front();rest.remove_prefix(1);
  const auto n=rest.find(quote);if(n==std::string_view::npos||n==0)return false;
  for(char c:rest.substr(0,n))if(c<0x21||c>0x7e||c=='<'||c=='>'||c=='&')return false;
  rest.remove_prefix(n+1);return true;
 }
};
inline bool complete(std::string_view payload)noexcept{
 if(payload.empty()||payload.find('\0')!=std::string_view::npos)return false;
 Cursor c{payload};c.take("\xef\xbb\xbf");c.ws();
 c.take("<?xml version=\"1.0\" encoding=\"UTF-8\"?>");c.ws();
 if(!c.take("<ZPlaneState"))return false;c.ws();if(!c.take(">"))return false;
 unsigned count=0;
 for(;;){
  c.ws();if(c.rest.starts_with("</ZPlaneState"))break;
  if(count==currentCount||!c.take("<PARAM")||c.rest.empty()||!Cursor::space(c.rest.front()))return false;
  ++count;
  std::string_view first,second;c.ws();if(!c.attr(first)||c.rest.empty()||!Cursor::space(c.rest.front()))return false;
  c.ws();if(!c.attr(second)||first==second)return false;c.ws();
  if(!c.take("/>")){if(!c.take(">"))return false;c.ws();if(!c.take("</PARAM"))return false;c.ws();if(!c.take(">"))return false;}
 }
 if(count!=legacyCount&&count!=currentCount)return false;
 c.ws();if(!c.take("</ZPlaneState"))return false;c.ws();if(!c.take(">"))return false;c.ws();return c.rest.empty();
}
}
