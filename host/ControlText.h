#pragma once
#include <charconv>
#include <cmath>
#include <string>
#include <string_view>
namespace zpText {
enum class Unit { percent, hz, integer, db };
inline Unit unit(std::string_view id) noexcept {
 if(id=="input_gain"||id=="output_gain")return Unit::db;
 if(id=="lfo_rate"||id=="step_rate")return Unit::hz;
 if(id.starts_with("dyn")||id.starts_with("designer"))return Unit::integer;
 return Unit::percent;
}
inline std::string_view trim(std::string_view s) noexcept {
 auto ws=[](char c){return c==' '||c=='\t'||c=='\r'||c=='\n';};
 while(!s.empty()&&ws(s.front()))s.remove_prefix(1);
 while(!s.empty()&&ws(s.back()))s.remove_suffix(1);
 return s;
}
inline std::string format(double v,Unit u){
 char b[64];auto n=std::to_chars(b,b+sizeof b,u==Unit::percent?v*100.:v,std::chars_format::fixed,u==Unit::integer?0:u==Unit::hz?2:1);
 if(n.ec!=std::errc{})return {};
 std::string s(b,n.ptr);
 if(s.find('.')!=std::string::npos){while(s.back()=='0')s.pop_back();if(s.back()=='.')s.pop_back();}
 if(s=="-0")s="0";
 if(u==Unit::percent)s+=" %";else if(u==Unit::hz)s+=" Hz";else if(u==Unit::db)s+=" dB";
 return s;
}
inline bool parse(std::string_view s,Unit u,double low,double high,double& result) noexcept {
 s=trim(s);const auto suffix=u==Unit::percent?std::string_view("%"):u==Unit::hz?std::string_view("Hz"):u==Unit::db?std::string_view("dB"):std::string_view{};
 if(!suffix.empty()&&s.ends_with(suffix)){s.remove_suffix(suffix.size());s=trim(s);}
 if(s.starts_with('+'))s.remove_prefix(1);
 if(s.empty())return false;
 double v=0;const auto q=std::from_chars(s.data(),s.data()+s.size(),v);
 if(q.ec!=std::errc{}||q.ptr!=s.data()+s.size()||!std::isfinite(v))return false;
 if(u==Unit::percent)v*=.01;
 if((v<low&&float(v)!=float(low))||(v>high&&float(v)!=float(high))||(u==Unit::integer&&v!=std::round(v)))return false;
 if(v<low)v=low;if(v>high)v=high;
 result=v;return true;
}
}
