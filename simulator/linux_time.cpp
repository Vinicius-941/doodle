#include "linux_time.h"
#include <algorithm>
#include <ctime>
#include <iomanip>
#include <sstream>

LinuxTime::LinuxTime():start(Clock::now()),previous(start){}
double LinuxTime::monotonicSeconds()const{return std::chrono::duration<double>(Clock::now()-start).count();}
double LinuxTime::frameDeltaSeconds()const{return delta;}
std::int64_t LinuxTime::epochNow()const{return manual?manualUtc+static_cast<std::int64_t>(monotonicSeconds()):static_cast<std::int64_t>(std::time(nullptr));}
std::int64_t LinuxTime::unixSeconds()const{return epochNow();}
int LinuxTime::utcOffsetMinutes()const{return offset;}
std::string LinuxTime::localDateTime()const{std::time_t local=static_cast<std::time_t>(epochNow()+std::int64_t(offset)*60);std::tm tm{};gmtime_r(&local,&tm);std::ostringstream out;out<<std::put_time(&tm,"%Y-%m-%d %H:%M");return out.str();}
bool LinuxTime::configureCivilTime(int minutes,bool setManual,const std::string& text){if(minutes < -840||minutes>840)return false;std::int64_t newEpoch=0;if(setManual){if(text.size()!=16||text[4]!='-'||text[7]!='-'||text[10]!=' '||text[13]!=':')return false;auto digit=[&](std::size_t a,std::size_t n,int&v){v=0;for(std::size_t i=a;i<a+n;++i){if(text[i]<'0'||text[i]>'9')return false;v=v*10+text[i]-'0';}return true;};int y,m,d,h,mi;if(!digit(0,4,y)||!digit(5,2,m)||!digit(8,2,d)||!digit(11,2,h)||!digit(14,2,mi)||m<1||m>12||h>23||mi>59||d<1||d>31)return false;std::tm tm{};tm.tm_year=y-1900;tm.tm_mon=m-1;tm.tm_mday=d;tm.tm_hour=h;tm.tm_min=mi;const auto civil=static_cast<std::int64_t>(timegm(&tm));std::tm check{};time_t temp=static_cast<time_t>(civil);gmtime_r(&temp,&check);if(check.tm_year!=tm.tm_year||check.tm_mon!=tm.tm_mon||check.tm_mday!=tm.tm_mday)return false;newEpoch=civil-std::int64_t(minutes)*60;}offset=minutes;manual=setManual;if(manual){manualUtc=newEpoch;start=previous=Clock::now();delta=1.0/60.0;}return true;}
void LinuxTime::nextFrame(){auto now=Clock::now();delta=std::clamp(std::chrono::duration<double>(now-previous).count(),0.0,0.1);previous=now;}
