// Route steps per map, from the map audit (mod/research/audit, section 2 of each map file).
// Included inside objective.cpp. Fields: map, end ("*N" brush model or "name:targetname"), point,
// proximity, Home text, flags (ROUTE_BOX, ROUTE_WAIT, ROUTE_AREA).
// Every end checked against research/ents/<map>.txt; points are trigger centres at floor + 40 unless
// a door, button or socket is the place. Notes per map: research/audit/route_notes.md.
#pragma once
const RouteStep kRoute[] = {
    // sp_a1_wakeup: carrying Wheatley from the hub to the breaker socket
    {"sp_a1_wakeup", "*6", {7000, 1226, 424}, 100, "the way on", 0},
    {"sp_a1_wakeup", "*61", {8032, 1216, 408}, 80, "the door ahead", 0},
    {"sp_a1_wakeup", "*24", {8876, 1216, 392}, 100, "the way on", 0},
    {"sp_a1_wakeup", "*1", {10828, 1344, 424}, 80, "the stairs", ROUTE_WAIT},
    {"sp_a1_wakeup", "*15", {10920, 1188, 280}, 80, "the drop", 0},
    {"sp_a1_wakeup", "*67", {9991, 1285, -340}, 100, "the way on", 0},
    {"sp_a1_wakeup", "*49", {8976, 1232, -440}, 80, "the breaker room", 0},
    {"sp_a1_wakeup", "*48", {8990, 1091, -640}, 60, "the socket", ROUTE_WAIT},

    // sp_a1_intro3: to the podium; door logic and the tutorial take over after the fall
    {"sp_a1_intro3", "*42", {-160, 408, 1144}, 80, "the way on", 0},
    {"sp_a1_intro3", "*53", {-96, 848, 1009}, 60, "the podium", 0},

    // sp_a1_intro7
    {"sp_a1_intro7", "*41", {400, 0, 1384}, 80, "the door", 0},
    {"sp_a1_intro7", "*47", {-374, -444, 1252}, 250, "Wheatley", ROUTE_AREA},
    {"sp_a1_intro7", "*25", {-640, -624, 1272}, 100, "under Wheatley", ROUTE_WAIT},
    {"sp_a1_intro7", "*32", {-1056, -454, 1279}, 80, "the opened panel", ROUTE_WAIT},
    {"sp_a1_intro7", "*42", {-1334, -414, 1279}, 80, "the airlock", 0},
    {"sp_a1_intro7", "*40", {-2544, -416, 1240}, 80, "the way on", 0},
    {"sp_a1_intro7", "*12", {-2464, 160, 1240}, 80, "the exit door", 0},
    {"sp_a1_intro7", "*50", {-2208, 376, 1256}, 80, "the exit", 0},

    // sp_a2_bridge_the_gap: entry door and the hallway door; door logic after
    {"sp_a2_bridge_the_gap", "*29", {-1296, -640, 1192}, 80, "the way on", 0},
    {"sp_a2_bridge_the_gap", "*40", {-640, -640, 1192}, 80, "the hallway door", 0},

    // sp_a2_turret_intro: exit is an airlock walk, no elevator
    {"sp_a2_turret_intro", "*17", {464, -1888, -88}, 80, "the door", 0},
    {"sp_a2_turret_intro", "*29", {704, 80, 40}, 150, "the exit door", ROUTE_AREA},
    {"sp_a2_turret_intro", "*16", {48, 392, -152}, 80, "the airlock", ROUTE_BOX},
    {"sp_a2_turret_intro", "*1", {-336, 392, -152}, 80, "the exit", 0},

    // sp_a2_laser_relays: corridor to the lift; door logic after
    {"sp_a2_laser_relays", "*36", {-470, -704, -74}, 80, "the lift", 0},

    // sp_a2_column_blocker: entry and the surprise room; door logic after
    {"sp_a2_column_blocker", "*87", {-76, -1040, 296}, 80, "the way on", 0},
    {"sp_a2_column_blocker", "*88", {-64, -840, 296}, 80, "the office door", 0},

    // sp_a2_bts1
    {"sp_a2_bts1", "*147", {-9904, -2432, -88}, 80, "out of the lift", 0},
    {"sp_a2_bts1", "*32", {-9248, -1952, 8}, 80, "the test chamber", 0},
    {"sp_a2_bts1", "*99", {-9408, -1280, 40}, 400, "the test chamber", ROUTE_AREA},
    {"sp_a2_bts1", "*86", {-3392, -1616, 40}, 100, "out through the opening", ROUTE_WAIT},
    {"sp_a2_bts1", "*20", {-2816, -1576, 40}, 80, "follow Wheatley", 0},
    {"sp_a2_bts1", "*28", {-2400, -1056, 40}, 80, "follow Wheatley", 0},
    {"sp_a2_bts1", "*2", {-2024, -736, 40}, 80, "follow Wheatley", 0},
    {"sp_a2_bts1", "*16", {-1280, -784, 168}, 80, "follow Wheatley", 0},
    {"sp_a2_bts1", "*13", {-1072, -888, 104}, 80, "follow Wheatley", 0},
    {"sp_a2_bts1", "*21", {-432, -896, -24}, 80, "follow Wheatley", 0},
    {"sp_a2_bts1", "*34", {8, -928, -24}, 80, "follow Wheatley", 0},
    {"sp_a2_bts1", "*33", {416, -928, -24}, 80, "follow Wheatley", 0},
    {"sp_a2_bts1", "*14", {832, -432, -24}, 80, "follow Wheatley", 0},
    {"sp_a2_bts1", "*18", {976, -784, -24}, 80, "follow Wheatley", 0},
    {"sp_a2_bts1", "*35", {864, -1312, -56}, 80, "follow Wheatley", 0},
    {"sp_a2_bts1", "*29", {864, -1488, -56}, 80, "follow Wheatley", 0},
    {"sp_a2_bts1", "*30", {1264, -1344, -440}, 80, "the way out", 0},

    // sp_a2_bts2
    {"sp_a2_bts2", "*33", {768, -3920, 8}, 80, "follow Wheatley", 0},
    {"sp_a2_bts2", "*14", {1472, -4144, -24}, 100, "follow Wheatley", 0},
    {"sp_a2_bts2", "*35", {1440, -3776, 9}, 120, "follow Wheatley", 0},
    {"sp_a2_bts2", "*41", {1992, -2816, -24}, 160, "the way out of this room", ROUTE_AREA},
    {"sp_a2_bts2", "*26", {1856, -2624, 8}, 80, "the way on", 0},
    {"sp_a2_bts2", "*31", {1632, -2496, 24}, 80, "the way on", 0},
    {"sp_a2_bts2", "*7", {1392, -2496, 4}, 80, "the way on", 0},
    {"sp_a2_bts2", "*38", {1296, -2080, 24}, 80, "the way on", 0},
    {"sp_a2_bts2", "*40", {1320, -1680, 8}, 80, "the way on", 0},
    {"sp_a2_bts2", "*1", {1312, -1296, 296}, 80, "the way on", 0},
    {"sp_a2_bts2", "*5", {1312, -627, 268}, 80, "the way on", 0},
    {"sp_a2_bts2", "*180", {1312, -272, 280}, 70, "the way on", 0},
    {"sp_a2_bts2", "*177", {1400, 32, 275}, 70, "the way on", 0},
    {"sp_a2_bts2", "*185", {2210, 636, 309}, 70, "the way on", 0},
    {"sp_a2_bts2", "*172", {2204, 1056, 280}, 70, "the way on", 0},
    {"sp_a2_bts2", "*186", {2208, 1468, 280}, 60, "the lift", 0},

    // sp_a2_bts3
    {"sp_a2_bts3", "*48", {4720, 948, 164}, 80, "follow Wheatley", 0},
    {"sp_a2_bts3", "*68", {4882, -512, 135}, 96, "follow Wheatley's light", ROUTE_BOX},
    {"sp_a2_bts3", "*78", {5556, -304, 168}, 96, "follow Wheatley's light", 0},
    {"sp_a2_bts3", "*14", {6013, -128, 168}, 96, "follow Wheatley's light", ROUTE_BOX},
    {"sp_a2_bts3", "*77", {6144, 136, 168}, 96, "follow Wheatley's light", 0},
    {"sp_a2_bts3", "*19", {6560, 576, 184}, 96, "follow Wheatley's light", ROUTE_BOX},
    {"sp_a2_bts3", "*74", {6920, 893, 184}, 96, "follow Wheatley's light", ROUTE_BOX},
    {"sp_a2_bts3", "*27", {7232, 1696, 136}, 96, "follow Wheatley's light", ROUTE_BOX},
    {"sp_a2_bts3", "*94", {7232, 1906, 172}, 80, "the gap", ROUTE_AREA | ROUTE_BOX},
    {"sp_a2_bts3", "*45", {7184, 2848, 40}, 120, "the drop", ROUTE_AREA | ROUTE_BOX},
    {"sp_a2_bts3", "*7", {7280, 2976, -248}, 300, "the moving panel", 0},
    {"sp_a2_bts3", "*79", {8944, 2996, -216}, 120, "the way on", 0},
    {"sp_a2_bts3", "*54", {9176, 3152, -216}, 96, "the way on", 0},
    {"sp_a2_bts3", "*66", {9152, 3584, -408}, 96, "the way on", 0},
    {"sp_a2_bts3", "*25", {9152, 3904, -471}, 96, "the way on", ROUTE_BOX},
    {"sp_a2_bts3", "*80", {9280, 4688, -456}, 96, "the way on", ROUTE_BOX},
    {"sp_a2_bts3", "*16", {9616, 5192, -456}, 96, "the way on", ROUTE_BOX},
    {"sp_a2_bts3", "*76", {9344, 5528, -344}, 96, "the way on", 0},
    {"sp_a2_bts3", "*34", {9208, 6708, -216}, 200, "across the dark gap", ROUTE_AREA | ROUTE_BOX},
    {"sp_a2_bts3", "*46", {8567, 6356, -280}, 96, "the way on", 0},
    {"sp_a2_bts3", "*50", {8432, 6320, -280}, 96, "the way on", 0},
    {"sp_a2_bts3", "*62", {7660, 5640, -344}, 96, "the way on", 0},
    {"sp_a2_bts3", "*37", {7544, 5120, -344}, 96, "the way on", 0},
    {"sp_a2_bts3", "*32", {7144, 5056, -568}, 300, "the way down", ROUTE_AREA},
    {"sp_a2_bts3", "*103", {7104, 5056, -1144}, 300, "the way down", ROUTE_AREA},
    {"sp_a2_bts3", "*59", {6064, 4928, -1752}, 120, "the way out", 0},
    {"sp_a2_bts3", "*23", {5952, 4624, -1752}, 80, "the way out", 0},

    // sp_a2_bts4
    {"sp_a2_bts4", "*25", {1784, -3704, 7192}, 96, "follow Wheatley", 0},
    {"sp_a2_bts4", "*1", {2720, -4288, 6696}, 96, "follow Wheatley", 0},
    {"sp_a2_bts4", "*36", {3221, -4799, 6688}, 96, "follow Wheatley", 0},
    {"sp_a2_bts4", "*81", {2486, -4920, 6696}, 120, "follow Wheatley", 0},
    {"sp_a2_bts4", "*113", {2192, -6296, 6696}, 96, "follow Wheatley", 0},
    {"sp_a2_bts4", "*86", {1976, -6360, 6664}, 80, "follow Wheatley", 0},
    {"sp_a2_bts4", "*104", {1448, -6626, 6942}, 80, "follow Wheatley", 0},
    {"sp_a2_bts4", "*106", {1760, -7328, 6792}, 80, "follow Wheatley", 0},
    {"sp_a2_bts4", "*109", {1254, -7295, 6697}, 150, "Wheatley's control room", 0},
    {"sp_a2_bts4", "*114", {1448, -7086, 6708}, 60, "the scanner", ROUTE_WAIT},
    {"sp_a2_bts4", "*127", {1505, -7548, 6697}, 96, "the way on", 0},
    {"sp_a2_bts4", "*143", {1024, -7536, 6696}, 80, "the way on", ROUTE_WAIT},
    {"sp_a2_bts4", "*140", {640, -7552, 6696}, 80, "Wheatley", 0},
    {"sp_a2_bts4", "*112", {446, -7230, 6670}, 96, "follow Wheatley", 0},
    {"sp_a2_bts4", "*40", {-768, -7372, 6696}, 96, "follow Wheatley", 0},
    {"sp_a2_bts4", "*57", {-2048, -7520, 6696}, 96, "follow Wheatley", ROUTE_BOX},
    {"sp_a2_bts4", "*51", {-2294, -7450, 6424}, 96, "follow Wheatley", ROUTE_BOX},
    {"sp_a2_bts4", "*50", {-3264, -7456, 6248}, 96, "follow Wheatley", 0},
    {"sp_a2_bts4", "*47", {-3584, -7368, 6248}, 96, "follow Wheatley", 0},
    {"sp_a2_bts4", "*49", {-4048, -7232, 6312}, 80, "the way out", 0},

    // sp_a2_bts5
    {"sp_a2_bts5", "*42", {2816, -1328, 3432}, 80, "follow Wheatley", 0},
    {"sp_a2_bts5", "*16", {2112, 16, 3688}, 80, "the way on", 0},
    {"sp_a2_bts5", "*14", {2112, 476, 3688}, 80, "the way on", 0},
    {"sp_a2_bts5", "*34", {2112, 784, 3688}, 80, "the way on", 0},
    {"sp_a2_bts5", "*51", {2942, 944, 3656}, 60, "the lift", 0},
    {"sp_a2_bts5", "*1", {2804, 944, 4392}, 80, "the way on", 0},
    {"sp_a2_bts5", "*38", {2624, 384, 4392}, 300, "the observation room", ROUTE_AREA},
    {"sp_a2_bts5", "*32", {2542, 663, 4392}, 64, "the way out", ROUTE_WAIT},
    {"sp_a2_bts5", "*58", {2470, 671, 4407}, 60, "the way out", 0},

    // sp_a2_core
    {"sp_a2_core", "*87", {-64, 2176, -88}, 80, "the way on", 0},
    {"sp_a2_core", "*44", {-1824, 0, 736}, 120, "the way on", 0},
    {"sp_a2_core", "*24", {-1620, 0, 296}, 60, "the door", 0},
    {"sp_a2_core", "*15", {-1844, 0, -26}, 100, "the vault", ROUTE_WAIT},
    {"sp_a2_core", "*272", {-1840, 0, -8}, 100, "the vault", ROUTE_WAIT},
    {"sp_a2_core", "*215", {0, -1280, 40}, 250, "the stalemate room", ROUTE_AREA},
    {"sp_a2_core", "*233", {0, -1280, 43}, 80, "the stalemate button", 0},
    {"sp_a2_core", "*13", {329, -10, 0}, 80, "the socket", ROUTE_WAIT},
    {"sp_a2_core", "*18", {0, 324, 0}, 60, "the elevator", ROUTE_WAIT},

    // sp_a3_01
    {"sp_a3_01", "*31", {-568, -256, 296}, 140, "the way on", 0},
    {"sp_a3_01", "*30", {-624, 1648, 216}, 120, "the way on", 0},
    {"sp_a3_01", "*29", {-448, 4392, 178}, 160, "the way on", 0},
    {"sp_a3_01", "*17", {872, 5120, -280}, 100, "the doorway", 0},
    {"sp_a3_01", "*71", {3392, 4480, -368}, 100, "the way on", 0},
    {"sp_a3_01", "*96", {3693, 4482, -370}, 60, "the circuit breaker", 0},
    {"sp_a3_01", "*70", {5761, 4500, -448}, 80, "the exit door", ROUTE_AREA},

    // sp_a3_03
    {"sp_a3_03", "*32", {-6151, -2892, -5160}, 60, "the door", 0},
    {"sp_a3_03", "*119", {-6008, -1573, -5308}, 200, "the way on", 0},
    {"sp_a3_03", "*6", {-5944, -1032, -5144}, 80, "the way on", 0},
    {"sp_a3_03", "*7", {-6514, -112, -4888}, 100, "the way on", 0},
    {"sp_a3_03", "*91", {-6633, -169, -4860}, 60, "the circuit breaker", 0},
    {"sp_a3_03", "*52", {-6696, -96, -4888}, 80, "the door", 0},
    {"sp_a3_03", "*71", {-6196, 896, -4696}, 80, "the office door", 0},
    {"sp_a3_03", "*107", {-7936, 836, -4696}, 80, "the office door", 0},
    {"sp_a3_03", "*76", {-7856, 959, -4696}, 80, "the way on", 0},
    {"sp_a3_03", "*111", {-4979, 1026, -4824}, 80, "the lift", ROUTE_AREA},
    {"sp_a3_03", "*2", {-3841, 2112, -2761}, 80, "the pump room door", ROUTE_AREA},
    {"sp_a3_03", "*27", {-3232, 1568, -2456}, 100, "the way on", 0},
    {"sp_a3_03", "*145", {-3633, 1258, -2512}, 60, "the exit lift", 0},

    // sp_a3_jump_intro
    {"sp_a3_jump_intro", "*5", {336, 1016, 8}, 80, "the test chamber", 0},
    {"sp_a3_jump_intro", "*8", {-452, 896, 344}, 80, "the exit door", ROUTE_AREA},
    {"sp_a3_jump_intro", "*45", {-1376, 1820, 696}, 80, "the next chamber", 0},
    {"sp_a3_jump_intro", "*28", {-1660, 1576, 1544}, 80, "the exit", ROUTE_AREA},
    {"sp_a3_jump_intro", "*75", {-650, 2080, 1540}, 60, "the exit lift", 0},

    // sp_a3_bomb_flings
    {"sp_a3_bomb_flings", "*9", {144, -224, 40}, 300, "the test chamber", ROUTE_AREA},
    {"sp_a3_bomb_flings", "*16", {256, 1984, 616}, 120, "the exit", ROUTE_AREA},
    {"sp_a3_bomb_flings", "*32", {-256, 1546, 608}, 60, "the exit lift", 0},

    // sp_a3_crazy_box
    {"sp_a3_crazy_box", "*56", {2240, -764, -88}, 80, "the test chamber", 0},
    {"sp_a3_crazy_box", "*55", {1536, -1440, 72}, 80, "the exit door", ROUTE_AREA},
    {"sp_a3_crazy_box", "*51", {72, -1600, 1192}, 80, "the way on", ROUTE_AREA},
    {"sp_a3_crazy_box", "*69", {120, -1280, 1576}, 80, "the door", 0},
    {"sp_a3_crazy_box", "*119", {640, 198, 1952}, 60, "the exit lift", ROUTE_AREA},

    // sp_a3_transition01
    {"sp_a3_transition01", "*11", {-1936, -128, -6102}, 100, "the way on", 0},
    {"sp_a3_transition01", "*7", {-1216, -2111, -5897}, 80, "the pump room door", 0},
    {"sp_a3_transition01", "*10", {-2104, -1745, -5049}, 80, "the upper door", ROUTE_AREA},
    {"sp_a3_transition01", "*41", {-3232, 576, -4536}, 80, "the way on", 0},
    {"sp_a3_transition01", "name:potatos_prop", {-2920, 414, -4530}, 60, "potatOS", 0},
    {"sp_a3_transition01", "*118", {-2026, -128, -4128}, 60, "the exit lift", 0},

    // sp_a3_speed_ramp
    {"sp_a3_speed_ramp", "*3", {1024, 696, 40}, 80, "the test chamber", 0},
    {"sp_a3_speed_ramp", "*35", {-1168, 384, 424}, 80, "the exit door", ROUTE_AREA},
    {"sp_a3_speed_ramp", "*27", {-1344, 72, 424}, 80, "the next chamber", 0},
    {"sp_a3_speed_ramp", "*41", {712, -640, 413}, 100, "the exit", ROUTE_AREA},
    {"sp_a3_speed_ramp", "*46", {1254, -640, 416}, 60, "the exit lift", 0},

    // sp_a3_speed_flings
    {"sp_a3_speed_flings", "*22", {1536, -920, -24}, 80, "the test chamber", 0},
    {"sp_a3_speed_flings", "*1", {952, 1152, 40}, 80, "the exit", ROUTE_AREA},
    {"sp_a3_speed_flings", "*32", {378, 1152, 64}, 60, "the exit lift", 0},

    // sp_a3_portal_intro
    {"sp_a3_portal_intro", "*5", {2464, -1120, -2936}, 80, "the way on", 0},
    {"sp_a3_portal_intro", "*61", {2373, -96, -2600}, 80, "the door", 0},
    {"sp_a3_portal_intro", "*138", {2432, 1224, -2008}, 80, "the pump room", 0},
    {"sp_a3_portal_intro", "*135", {896, 1520, -1656}, 80, "the upper level", ROUTE_AREA},
    {"sp_a3_portal_intro", "*104", {2304, 987, -1640}, 80, "the exit door", ROUTE_AREA},
    {"sp_a3_portal_intro", "*21", {1700, -1402, -1482}, 60, "the office exit", 0},
    {"sp_a3_portal_intro", "*25", {256, -1014, -1632}, 60, "the lift", 0},
    {"sp_a3_portal_intro", "*53", {288, 688, 456}, 200, "the exit", ROUTE_AREA},
    {"sp_a3_portal_intro", "*22", {1694, -96, 568}, 80, "the way on", 0},
    {"sp_a3_portal_intro", "*155", {3453, -64, 600}, 60, "the shaft door", 0},
    {"sp_a3_portal_intro", "*163", {3840, 336, 5672}, 80, "the exit", ROUTE_AREA},

    // sp_a3_end: the elevator logic takes over after *130
    {"sp_a3_end", "*77", {-320, -913, -4999}, 60, "the door", 0},
    {"sp_a3_end", "*83", {192, 256, -3304}, 150, "the way up", ROUTE_AREA},
    {"sp_a3_end", "*52", {-552, 256, -2312}, 150, "the way up", ROUTE_AREA},
    {"sp_a3_end", "*110", {-1280, 256, -576}, 300, "the way up", ROUTE_AREA},
    {"sp_a3_end", "*87", {-1159, -227, 1581}, 60, "the big door button", 0},
    {"sp_a3_end", "*123", {-1864, 320, 872}, 60, "the lift", 0},
    {"sp_a3_end", "*66", {-1736, -384, 3112}, 100, "the way on", 0},
    {"sp_a3_end", "*130", {-2008, -832, 3368}, 80, "the exit", 0},

    // sp_a4_jump_polarity: the main exit is a prop_dynamic door the way-on logic misses
    {"sp_a4_jump_polarity", "*38", {1296, -64, 168}, 96, "the test chamber", 0},
    {"sp_a4_jump_polarity", "*15", {928, 2256, 424}, 150, "the exit door", ROUTE_AREA},
    {"sp_a4_jump_polarity", "*7", {2560, -4016, 408}, 96, "the way on", 0},

    // sp_a4_finale1
    {"sp_a4_finale1", "*59", {-1952, -7680, -24}, 80, "the way on", 0},
    {"sp_a4_finale1", "*23", {-2688, -7680, -12}, 60, "the faith plate", ROUTE_BOX},
    {"sp_a4_finale1", "*11", {-4800, -5120, -600}, 200, "the way on", ROUTE_AREA},
    {"sp_a4_finale1", "*81", {-5120, -1936, -728}, 150, "where the funnel goes", 0},
    {"sp_a4_finale1", "*30", {-8896, -2048, -216}, 100, "the platform", 0},
    {"sp_a4_finale1", "*31", {-10352, -2048, 104}, 80, "the way on", 0},
    {"sp_a4_finale1", "*84", {-10792, -2048, 120}, 80, "the way on", 0},
    {"sp_a4_finale1", "*32", {-10872, -2560, 134}, 80, "the way on", 0},
    {"sp_a4_finale1", "*71", {-11006, -2829, 363}, 80, "the way on", 0},
    {"sp_a4_finale1", "*53", {-10990, -1949, 363}, 80, "the way on", 0},
    {"sp_a4_finale1", "*69", {-12372, -1520, -144}, 120, "the way on", 0},
    {"sp_a4_finale1", "*54", {-12840, -1704, -200}, 80, "the way on", 0},
    {"sp_a4_finale1", "*1", {-12832, -3040, -136}, 80, "the exit", 0},

    // sp_a4_finale2
    {"sp_a4_finale2", "*70", {3376, 704, -156}, 96, "the way on", 0},
    {"sp_a4_finale2", "*42", {2112, 768, -16}, 150, "where the chamber goes", 0},
    {"sp_a4_finale2", "*4", {11696, 11712, 8232}, 80, "the exit door", 0},
    {"sp_a4_finale2", "*27", {11664, 11712, 8256}, 100, "the way on", 0},
    {"sp_a4_finale2", "*26", {176, 704, -156}, 96, "the way on", 0},
    {"sp_a4_finale2", "*104", {704, 208, -88}, 200, "the way on", ROUTE_AREA},
    {"sp_a4_finale2", "*55", {416, -968, -88}, 96, "the way on", 0},
    {"sp_a4_finale2", "*103", {67, -944, -472}, 200, "the way out", ROUTE_AREA},
    {"sp_a4_finale2", "*18", {-878, -1216, -472}, 96, "the way on", 0},
    {"sp_a4_finale2", "*25", {-2578, -1216, -504}, 96, "the way on", 0},
    {"sp_a4_finale2", "*161", {-3152, -1295, -280}, 150, "the exit door", ROUTE_AREA},
    {"sp_a4_finale2", "*172", {-3152, -1928, -280}, 80, "the exit", 0},

    // sp_a4_finale3
    {"sp_a4_finale3", "*58", {462, -2336, 168}, 80, "the way on", 0},
    {"sp_a4_finale3", "*42", {-32, -1032, -24}, 150, "the airlock", ROUTE_AREA},
    {"sp_a4_finale3", "*61", {-288, -360, -264}, 96, "the way on", 0},
    {"sp_a4_finale3", "*124", {-608, 992, -280}, 150, "the way on", ROUTE_AREA},
    {"sp_a4_finale3", "*118", {-256, 1444, 168}, 96, "the way on", 0},
    {"sp_a4_finale3", "*119", {-240, 4736, -8}, 150, "where the funnel goes", 0},
    {"sp_a4_finale3", "*129", {-616, 5376, 556}, 80, "the exit", 0},

    // sp_a4_finale4: up to the arena only; nothing during the fight
    {"sp_a4_finale4", "*144", {-1680, -160, -1496}, 96, "the way on", 0},
    {"sp_a4_finale4", "*8", {0, -120, -1360}, 96, "the breaker room", 0},
    {"sp_a4_finale4", "*148", {8, -33, -1372}, 60, "the socket", 0},
};
