// SPDX-License-Identifier: GPL-3.0-or-later
// Standalone Win64 test. The anonymous mapping never reaches a game directory.
#include "../vsrf.c"
#include <assert.h>
#include <stdio.h>

int main(void) {
    int values[TV_OPTION_COUNT];
    assert(!tv_read_options(values) && !tv_set_option(TV_GLOW,1));
    tv.mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,PAGE_BYTES,NULL);
    assert(tv.mapping);
    tv.base=MapViewOfFile(tv.mapping,FILE_MAP_ALL_ACCESS,0,0,PAGE_BYTES);
    volatile LONG *reader=MapViewOfFile(tv.mapping,FILE_MAP_ALL_ACCESS,0,0,PAGE_BYTES);
    assert(tv.base && reader);
    swap32(PRODUCER_STATE,1);
    swap32(PRODUCER_TAG,DGTV_TAG);
    swap32(FOCUS,1);
    swap32(VISIBLE,1);
    write64(READER_HEARTBEAT,1);
    assert(tv_focused() && !tv_read_options(values) && !tv_set_option(TV_GLOW,1));
    swap32(TV_CAPS,TV_PROTOCOL);
    swap32(EXIT_REQUEST,2);
    for (unsigned i=0;i<3;i++) swap32(MOTION_SLOTS+4*i,1);
    assert(!tv_read_options(NULL) && !tv_set_option(TV_OPTION_COUNT,1));
    assert(!tv_set_option(TV_FPS,25));
    for (unsigned i=0;i<TV_OPTION_COUNT;i++) {
        assert(!tv_set_option(i,tv_min[i]-1) && !tv_set_option(i,tv_max[i]+1));
        swap32(TV_ACTUAL+4*i,tv_min[i]);
        assert(tv_set_option(i,tv_max[i]));
        assert(read32(TV_REQUEST+4*i)==tv_max[i]+1);
    }
    assert(tv_read_options(values) && !memcmp(values,tv_max,sizeof values));
    assert(tv_set_option(TV_EV,0) && read32(TV_REQUEST)==1);
    assert(tv_read_options(values) && values[TV_EV]==0);
    swap32(TV_REQUEST+4*TV_FPS,0);
    swap32(TV_ACTUAL+4*TV_FPS,45);
    assert(tv_read_options(values) && values[TV_FPS]==45);
    swap32(TV_ACTUAL+4*TV_FPS,26);
    assert(tv_read_options(values) && values[TV_FPS]==15);
    const unsigned revoke[]={FOCUS,VISIBLE,TV_CAPS,PRODUCER_STATE,PRODUCER_TAG};
    for (unsigned i=0;i<_countof(revoke);i++) {
        assert(tv_set_option(TV_BRIGHT,150));
        LONG prev=swap32(revoke[i],0);
        assert(!tv_read_options(values) && !tv_set_option(TV_GLOW,1));
        for (unsigned j=0;j<TV_OPTION_COUNT;j++) assert(!read32(TV_REQUEST+4*j));
        swap32(revoke[i],prev);
        assert(tv_read_options(values) && values[TV_BRIGHT]==50);
    }
    assert(tv_set_option(TV_EV,3));
    tv.seen_at=GetTickCount64()-INPUT_MS;
    assert(!tv_focused() && read32(TV_REQUEST)==0);
    assert(read32(EXIT_REQUEST)==2);
    for (unsigned i=0;i<3;i++) assert(read32(MOTION_SLOTS+4*i)==1);
    write64(READER_HEARTBEAT,2);
    assert(tv_set_option(TV_CRT,1));
    tv_close();
    assert(!reader[PRODUCER_STATE/4] && !reader[TV_REQUEST/4+TV_CRT]);
    assert(UnmapViewOfFile((const void *)reader));
    puts("PASS Digamma PTV1 negotiation, pending settings, bounds, focus, expiry, isolation and cleanup");
    return 0;
}
