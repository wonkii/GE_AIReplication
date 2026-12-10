// g++ -std=c++17 -O2 -Wall -Wextra -Werror Tools/Tests/Movement/test_observer_jitter.cpp -o test_observer_jitter
#include "../../../Source/GE_AIReplication/Private/Research/ObserverSmoothing/Core/ObserverJitter.h"
#include <cassert>
#include <cmath>
#include <iostream>
int main()
{
    double a = -1.; float s = -1.f, j = 0.f, g = 0.f;
    auto u = [&](double arrival,float stamp){ return ObserverJitter::Update(arrival,stamp,.5f,a,s,j,g); };
    assert(u(1.,1.f)); assert(!u(1.1,1.1f)); assert(j<1e-6f);
    const auto oldA=a; const auto oldS=s; const auto oldJ=j;
    assert(!u(1.15,1.1f)); assert(!u(1.16,1.05f)); assert(!u(1.17,0.f));
    assert(a==oldA && s==oldS && j==oldJ);
    assert(!u(1.25,1.2f)); assert(std::abs(j-.05f/16)<1e-6f);
    assert(u(2.,1.3f)); assert(j==0.f && g==0.f);
    assert(u(2.7,10.f)); assert(u(2.8,1.f)); assert(j==0.f && s==1.f);
    std::cout << "observer jitter: PASS\n";
}
