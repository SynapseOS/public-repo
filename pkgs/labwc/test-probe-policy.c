#include <assert.h>
#include <stdio.h>
#include "probe-policy.h"
int main(void) {
    struct probe_policy p = {0};
    int count = 0;
    for (int i=0; i<=6086; i++) {
        if (probe_due(&p,i,false,false)) {assert(i==5);count++;}
    }
    assert(count==1);
    assert(probe_due(&p,6087,true,false));
    p.pid=123;
    for(int t=6088;t<6125;t++)assert(!probe_due(&p,t,t%2,false));
    p.pid=0;
    assert(!probe_due(&p,6125,false,false));
    assert(probe_due(&p,6126,true,false));
    assert(!probe_due(&p,6127,false,false));
    assert(!probe_due(&p,6128,true,false));
    assert(!probe_due(&p,6155,true,false));
    assert(probe_due(&p,6156,true,false));
    assert(!probe_due(&p,6200,true,false));
    assert(probe_due(&p,6201,true,true));
    puts("PASS idle 6086s=1, hover, overlap, cooldown, renderer change");
}
