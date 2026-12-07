// Host test: clang++ -std=c++17 -Imain/ui main/ui/model/system_monitor_model.cpp tests/test_system_monitor_model.cpp && ./a.out
#include "model/system_monitor_model.hpp"
#include <cassert>
#include <cstdio>
using namespace system_monitor;
int main(){
 double a,b,c; assert(parse_loadavg("0.68 1.64 2.48 2/324 578702\n",a,b,c)&&a==0.68&&c==2.48);
 uint64_t idle,total; assert(parse_cpu_line("cpu  12066 1 11232 20723 24443 0 278 0 0 0",idle,total)); assert(idle==45166&&total==68743);
 std::string n; uint64_t t; long r;
 assert(parse_proc_stat_line("123 (my (weird) proc) S 1 123 123 0 -1 4194560 1000 0 0 0 100 50 0 0 20 0 1 0 5000 1000000 2500 18446744073709551615 0 0 0 0 0",n,t,r));
 assert(n=="my (weird) proc"&&t==150&&r==2500);
 assert(format_uptime(3725)=="1 h 2 min"&&format_size_mb(1536)=="1.5 GB"&&format_size_mb(85)=="85 MB");
 Sampler s; assert(s.core_history(0)[0]==kNoSample);
 Snapshot x=s.sample(); assert(s.core_history(0)[kHistory-1]>=0&&s.core_history(0)[kHistory-1]<=100&&s.core_history(0)[kHistory-2]==kNoSample);
 s.sample(); assert(s.core_history(0)[kHistory-3]==kNoSample&&s.core_history(0)[kHistory-2]!=kNoSample); s.sample_processes(3); printf("ok cores=%d\n",x.cores);
}
