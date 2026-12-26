#include "swipe.hpp"
#include <cassert>
#include <string_view>
#include <iostream>

int main() {
    Swipe s;
    auto begin = [&](int n=3, unsigned delay=40, bool allow=true) {
        for(int i=0;i<n;++i) s.down(i, i*delay, 200+90*i, 300, allow);
    };
    auto drag = [&](int x, int y) {
        for(int i=0;i<3;++i) s.move(i, 200+90*i+x, 300+y);
    };
    auto end = [&](int n=3, int delay=40, int now=280) {
        const char* result=nullptr;
        for(int i=0;i<n;++i) {
            assert(!result);
            result=s.up(i,now+i*delay);
        }
        return std::string_view(result?result:"");
    };
    for(int i=1;i<=4;++i) {
        begin(i); drag(120,0);
        assert(end(i)==(i==3?"previous":""));
    }
    begin(); drag(-100,10); assert(end()=="next");
    begin(); drag(20,-110); assert(end()=="overview");
    begin(); drag(-15,94); assert(end().empty());
    begin(); drag(20,130); assert(end()=="close");
    begin(); drag(20,130); drag(0,8); assert(end().empty());
    begin(); drag(20,130); s.move(1,290,310); assert(end().empty());
    begin(3,120); drag(59,16); s.move(2,404,302); assert(end()=="previous");
    begin(); drag(-58,12); s.move(0,180,302); assert(end()=="next");
    assert(onPanel("[[Auto]]","eDP-1") && onPanel("","eDP-1") && onPanel("eDP-1","eDP-1") && !onPanel("DP-1","eDP-1"));
    begin(); drag(89,86); assert(end().empty());
    begin(); drag(115,0); drag(30,0); assert(end().empty());
    begin(); drag(-125,0); s.move(1,290,300); assert(end().empty());
    begin(); drag(110,0); s.move(0,100,300); assert(end().empty());
    begin(3,190); drag(110,0); assert(end().empty());
    begin(3,30,false); drag(110,0); assert(end().empty());
    begin(); drag(110,0); assert(end(3,245).empty());
    begin(); drag(110,0); assert(end(3,30,2100).empty());
    begin(); drag(110,0); s.blocked=true; assert(end().empty());
    begin(2); drag(110,0); assert(!s.blocked); s.down(2,80,380,300,true); drag(120,0); assert(end().empty());
    std::cout << "OK directions, 1-4 fingers, pinch, sideways drift, reversal, excluded zones, hold and staggered release\n";
}
