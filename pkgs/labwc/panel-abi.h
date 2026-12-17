#ifndef SYN_PANEL_V1
#define SYN_PANEL_V1 0x463b
/* Single owner: query (0), preview (1), confirm (2), revert (3).
 * state: idle (0), applying (1), preview (2), confirming (3), reverting (4). */
struct syn_panel_v1 {
    unsigned int version, action, hz, current_hz, maximum_hz, state;
    int error;
    unsigned char edid[128];
};
#endif
