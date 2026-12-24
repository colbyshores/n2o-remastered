# Function map

Every function of 200 bytes or more in N2O.EXE and NEW.EXE, and the smaller ones
that have a name. Names are ours unless they come from the matched C; they follow
what the function does, as far as we know it. Regenerate the tables from
`tools/re/names.csv` with `python3 tools/re/n2o_re.py map`.

- **C** = matched C exists in `decomp/`.
- **Kind** decides the treatment: *Sony library* and *drawing* are replaced, the
  rest is rewritten.
- For one function in full: `python3 tools/re/n2o_re.py dis n2o ADDRESS`.
  Decompiler output: `analysis/pseudo/` after `tools/re/n2o_ghidra.py`.

## What the two programs are

| Program | Role |
|---|---|
| N2O.EXE (`ovl_n2o`) | the whole game: title, menus, options, saves, credits and play |
| NEW.EXE (`ovl_new`) | plays the four movies and the start-up pictures, then ends. It holds **no menus** |

The boot program loads NEW.EXE, then N2O.EXE. When the game is completed N2O.EXE
ends, NEW.EXE plays the end movie, and N2O.EXE starts again with the scores kept
in low memory (80064710, 8006487C).

## Caution for "drawing" functions

Some drawing functions contain rules: `objects_view_1p` and `objects_view_2p`
(contact, recycling), the wall-shadow handlers 80038288, 80038334 and 8003841C
(enemies shoot), `camera_step`, and `view_draw_entry` (starts play). `FLOW.md`
section 1 lists them.

<!-- tables -->
## N2O.EXE

| Address | Bytes | Kind | Name | What it does | Called by | C |
|---|---|---|---|---|---|---|
| 8002153C | 560 | gameplay | `pad_read` | decodes both controllers into g.pad and g.stick; missing-pad bits | load_checked, main, credits_run |  |
| 8002176C | 64 | loading | `checksum_file` | word sum against CHECKSUM.BIN | load_checked | yes |
| 800217AC | 348 | loading | `load_checked` | load a file, compare its checksum, offer retry | main | yes |
| 80021908 | 44 | gameplay | `matrix_identity` |  | main, hud_frame | yes |
| 80021934 | 28 | gameplay | `ship_object_init` |  | main | yes |
| 80021950 | 48 | gameplay | `rng2_next` | unused second generator | pointer or none | yes |
| 80021980 | 624 | gameplay | `level_reset` | timers, egg markers, seed, speed 70 | main, level_request_run, level_step, level_init | yes |
| 80021BF0 | 172 | drawing | `display_prime` |  | main | yes |
| 80021C9C | 1812 | gameplay | `frame_update_draw` | one step: state machine, update, draw list | main | yes |
| 800223B0 | 2744 | gameplay | `main` | start-up, then the frame loop | pointer or none |  |
| 80022E68 | 1664 | gameplay | `level_parse` | tube block to runtime tables, difficulty shift, bonus edges | level_load |  |
| 800234E8 | 400 | loading | `level_load` | pick the archive entry, unpack, parse, choose tube animation | main, level_request_run | yes |
| 80023678 | 12 | gameplay | `level_request` |  | level_show, menus | yes |
| 80023684 | 164 | loading | `level_request_run` | runs g.request between frames | main | yes |
| 80023728 | 100 | loading | `sound_bank_load` |  | main | yes |
| 8002378C | 444 | front end | `hud_frame` | attract logo, then HUD and pause effect | frame_update_draw |  |
| 80023948 | 13032 | drawing | `model_draw_wire` | not reached except through 8005AF88 | objects_draw |  |
| 80026C30 | 284 | drawing | `wire_prim_a` |  | model_draw_wire | yes |
| 80026D4C | 248 | drawing | `wire_prim_b` |  | model_draw_wire | yes |
| 80026E44 | 284 | drawing | `wire_prim_c` |  | model_draw_wire | yes |
| 80026F60 | 248 | drawing | `wire_prim_d` |  | model_draw_wire | yes |
| 80027058 | 284 | drawing | `wire_prim_e` |  | model_draw_wire | yes |
| 80027174 | 248 | drawing | `wire_prim_f` |  | model_draw_wire | yes |
| 8002726C | 1740 | gameplay | `attract_decide` | steer and fire bits from a 32-column threat map | attract_scan |  |
| 80027938 | 536 | gameplay | `attract_scan` | sorts objects ahead of the ship | attract_pilot | yes |
| 80027B50 | 180 | gameplay | `attract_pilot` | writes g.pad in attract mode and the tutorial | frame_update_draw | yes |
| 80027C04 | 128 | gameplay | `life_add` | extra life, lifeFlash | score_add, mushroom_collect | yes |
| 80027C84 | 368 | gameplay | `score_add` | score, extra-life steps, digits | main, hud_score_draw, offspring_collect, coin_collect and 9 more |  |
| 80027DF4 | 156 | gameplay | `coins_add` | capped at 999 | coin_collect, game_reset, page_level_bonus, players_reset | yes |
| 80027EE0 | 448 | drawing | `text_draw_centred` |  | page_ship_select |  |
| 800280EC | 508 | drawing | `lamps_draw` |  | frame_update_draw |  |
| 800282E8 | 1128 | drawing | `text_draw` |  | hud_eggs_draw, menu_footer_draw, pause_overlay, hud_weapons_draw and 2 more |  |
| 800287A8 | 228 | drawing | `text_draw_unused` |  | pointer or none |  |
| 8002888C | 88 | front end | `text_width` |  | menus | yes |
| 800288E4 | 228 | drawing | `text_draw_fit` |  | menus |  |
| 800289C8 | 176 | front end | `options_colours` |  | pause_overlay |  |
| 80028A78 | 376 | drawing | `options_backdrop` |  | pause_overlay | yes |
| 80028BF0 | 1780 | front end | `options_menu_update` | in-game options panel | pause_overlay | yes |
| 800292E4 | 944 | front end | `hud_eggs_draw` | egg bar, boss bar, drill warning | frame_update_draw |  |
| 80029744 | 1932 | front end | `menu_footer_draw` | button hints and tutorial line | menus | yes |
| 80029ED0 | 2292 | front end | `hud_score_draw` | scores, coins, stars, lives | frame_update_draw |  |
| 8002A7C4 | 656 | front end | `quit_prompt` | pause: continue or quit | pause_overlay | yes |
| 8002AA54 | 1148 | front end | `pause_overlay` | paused, options, game-over countdown | frame_update_draw | yes |
| 8002AED0 | 1668 | drawing | `pause_look_wire` |  | pause_look | yes |
| 8002B554 | 600 | drawing | `pause_look_shade` |  | pause_look |  |
| 8002B7AC | 80 | drawing | `pause_look` |  | hud_frame | yes |
| 8002B7FC | 136 | drawing | `hud_dial_table` |  | main | yes |
| 8002B884 | 3824 | front end | `hud_weapons_draw` | weapon, shields, firewalls, chain display | hud_frame |  |
| 8002C774 | 656 | front end | `help_text_measure` |  | help_popup |  |
| 8002CA04 | 2796 | front end | `help_popup` | pauses and explains g.helpObject | frame_update_draw |  |
| 8002D4F0 | 68 | gameplay | `object_alloc` | first slot without flag 0x10 | colorado_step, final_boss_step, termite_dead_step, tarantula_fire and 17 more | yes |
| 8002D534 | 52 | gameplay | `seed_next` | level stream g.seed | enemy_spawn | yes |
| 8002D568 | 428 | gameplay | `colorado_step` | type 0x12: bursts within 2 rings | objects_step | yes |
| 8002D714 | 140 | gameplay | `cloud_step` | type 0x08: spiral | objects_step | yes |
| 8002D7A0 | 100 | gameplay | `boss_shot_step` | type 0x21 | objects_step | yes |
| 8002D804 | 764 | gameplay | `final_boss_step` | type 0x20 | objects_step | yes |
| 8002DB00 | 336 | gameplay | `ladybug_step` | type 0x14: homes, 25 per step toward the player | objects_step | yes |
| 8002DC50 | 300 | gameplay | `termite_dead_step` | type 0x6D: tumbles ahead, dropping bursts | objects_step | yes |
| 8002DD7C | 400 | gameplay | `termite_step` | type 0x18 | objects_step | yes |
| 8002DF0C | 256 | gameplay | `ant_step` | type 0x17: follows its leader | objects_step | yes |
| 8002E00C | 420 | gameplay | `tarantula_fire` | web shot with lead | tarantula_step | yes |
| 8002E1B0 | 356 | gameplay | `tarantula_step` | type 0x16 | objects_step | yes |
| 8002E314 | 588 | gameplay | `firefly_fly_step` | type 0x2F | objects_step |  |
| 8002E560 | 260 | gameplay | `firefly_wall_step` | type 0x2E | objects_step | yes |
| 8002E664 | 56 | gameplay | `laser_hit_mark` |  | laser_step | yes |
| 8002E69C | 432 | gameplay | `firewall_sweep` | kills everything in a 900-unit window | objects_step | yes |
| 8002E84C | 772 | gameplay | `scorpion_step` | type 0x0C, lays mines | objects_step |  |
| 8002EB50 | 308 | gameplay | `caterpillar_step` | types 0x2B, 0x2C | objects_step, caterpillar_recycle_1p, caterpillar_recycle_2p | yes |
| 8002EC84 | 528 | gameplay | `butterfly_fly_step` | type 0x37 | objects_step | yes |
| 8002EE94 | 260 | gameplay | `butterfly_land_step` | type 0x0F | objects_step | yes |
| 8002EF98 | 292 | gameplay | `beetle_yellow_step` | type 0x09 | objects_step |  |
| 8002F0BC | 488 | gameplay | `mosquito_step` | type 0x11, drops larvae | objects_step | yes |
| 8002F2A4 | 596 | gameplay | `wasp_step` | type 0x10 | objects_step | yes |
| 8002F4F8 | 384 | gameplay | `fly_step` | type 0x19, acid | objects_step | yes |
| 8002F678 | 392 | gameplay | `widow_step` | type 0x13, webs | objects_step | yes |
| 8002F800 | 68 | gameplay | `cocoon_step` | type 0x0D | objects_step | yes |
| 8002F844 | 292 | gameplay | `beetle_red_blue_step` | types 0x0A, 0x0B | objects_step |  |
| 8002F968 | 140 | gameplay | `laser_fire_p1` |  | player_step | yes |
| 8002F9F4 | 140 | gameplay | `laser_fire_p2` |  | player_step | yes |
| 8002FA80 | 1368 | gameplay | `special_fire` | nine special weapons | player_step |  |
| 8002FFD8 | 304 | gameplay | `wall_touch` | bonus tube edge: spark, rumble | player_step | yes |
| 80030108 | 3064 | gameplay | `player_step` | zoom, steering, jump, weapons, brake, position | player2_step, player1_step |  |
| 80030D00 | 32 | gameplay | `player2_step` |  | objects_step | yes |
| 80030D20 | 32 | gameplay | `player1_step` |  | objects_step | yes |
| 80030D40 | 36 | gameplay | `enemy_shot_step` | types 0x05, 0x07, 0x27: 53 per step toward the player | objects_step | yes |
| 80030D64 | 212 | gameplay | `coin_step` | type 0x24 | objects_step | yes |
| 80030E38 | 92 | gameplay | `crate_step` | type 0x25 | objects_step | yes |
| 80030E94 | 284 | gameplay | `hit_test_laser` |  | laser_step, lightning_step | yes |
| 80030FB0 | 360 | gameplay | `hit_test_special` |  | orbit_shot_step, zigzag_shot_step, chain_shot_step, beam_shot_step and 3 more | yes |
| 80031118 | 204 | gameplay | `orbit_shot_step` | type 0x74 | objects_step | yes |
| 800311E4 | 296 | gameplay | `laser_step` | types 0x03, 0x04 | objects_step | yes |
| 8003130C | 336 | gameplay | `zigzag_shot_step` | type 0x4A | objects_step | yes |
| 8003145C | 744 | gameplay | `chain_shot_step` | type 0x43 | objects_step | yes |
| 80031744 | 396 | gameplay | `lightning_step` | type 0x42 | objects_step | yes |
| 800318D0 | 308 | gameplay | `beam_shot_step` | type 0x51 | objects_step | yes |
| 80031A04 | 308 | gameplay | `disc_shot_step` | type 0x5E | objects_step | yes |
| 80031B38 | 24 | gameplay | `disc_rest_step` | type 0x66 | objects_step | yes |
| 80031B50 | 168 | gameplay | `homing_target` | nearest lane within 22 rings | homing_shot_step | yes |
| 80031BF8 | 848 | gameplay | `homing_shot_step` | type 0x5A | objects_step |  |
| 80031F48 | 96 | gameplay | `crash_ring_step` | type 0x4B | objects_step | yes |
| 80031FA8 | 400 | gameplay | `crash_blast_step` | type 0x45 | objects_step | yes |
| 80032138 | 92 | gameplay | `pulse_fade_step` | type 0x46 | objects_step | yes |
| 80032194 | 92 | gameplay | `crash_debris_step` | type 0x47 | objects_step | yes |
| 800321F0 | 2052 | gameplay | `enemy_spawn` | chooses the class and fills the slot | objects_step |  |
| 800329F4 | 180 | gameplay | `shape_perimeter` |  | tube_morph_shape | yes |
| 80032AA8 | 684 | gameplay | `ring_table_base` | lane table of shape 0 | level_parse |  |
| 80032D54 | 648 | gameplay | `ring_table_other` | lane table of another shape | level_parse, tube_pulse_base, tube_wobble_shape, tube_morph_shape | yes |
| 80032FDC | 132 | gameplay | `lane_to_angle` |  | objects_step | yes |
| 80033060 | 228 | gameplay | `tube_pulse_base` | unused | pointer or none | yes |
| 80033144 | 276 | gameplay | `tube_wobble_shape` | shape 14, tube modes 2 and 5 | tube_anim_reset, objects_step | yes |
| 80033258 | 396 | gameplay | `tube_morph_shape` | shape 0, tube mode 1 | tube_anim_reset, objects_step | yes |
| 800333E4 | 308 | drawing | `beetle_legs` |  | objects_step, menu_insect_draw | yes |
| 80033518 | 104 | gameplay | `louse_dust` |  | objects_step | yes |
| 80033580 | 136 | gameplay | `tube_wave_turns` | tube mode 5: rings 115 to 146 | tube_anim_reset, objects_step | yes |
| 80033608 | 136 | gameplay | `tube_anim_reset` |  | tunnel_preview_draw | yes |
| 80033690 | 5828 | gameplay | `objects_step` | dispatches the 150 objects, counts them, drill timer | bonus_step, level_step |  |
| 80034DD4 | 156 | drawing | `model_uv_patch_a` |  | model_uv_patch | yes |
| 80034E70 | 152 | drawing | `model_uv_patch_b` |  | model_uv_patch | yes |
| 80034F08 | 188 | drawing | `model_uv_patch_c` |  | model_uv_patch | yes |
| 80034FC4 | 140 | drawing | `model_uv_patch` | once, after loading SHIP.TMD | main | yes |
| 80035050 | 360 | drawing | `ant_legs` |  | objects_draw, menu_insect_draw | yes |
| 800351B8 | 248 | drawing | `widow_legs` |  | objects_draw, menu_insect_draw | yes |
| 800352B0 | 244 | drawing | `tarantula_legs` |  | objects_draw, menu_insect_draw | yes |
| 800353A4 | 340 | gameplay | `enemy_fire` | shot type 0x05 | wall_shadow_0f, wall_shadow_0b, wall_shadow_17 | yes |
| 800354F8 | 180 | gameplay | `offspring_collect` | type 0x33: star and 1000 points | objects_view_1p, objects_view_2p | yes |
| 800355AC | 68 | gameplay | `laser_hit_flash` |  | zigzag_shot_step, lightning_step, objects_view_1p, objects_view_2p | yes |
| 800355F0 | 332 | drawing | `tube_rainbow` | after an extra life | objects_view_1p, objects_view_2p |  |
| 8003573C | 168 | drawing | `tube_pulse_ring` |  | objects_view_1p, objects_view_2p | yes |
| 800357E4 | 140 | gameplay | `sweep_add` | coloured stripe that announces a spawn | enemy_spawn, objects_step, enemy_recycle_1p, enemy_recycle_2p and 2 more | yes |
| 80035870 | 264 | drawing | `sweep_column` |  | sweeps_draw | yes |
| 80035978 | 472 | drawing | `sweeps_draw` |  | objects_view_1p, objects_view_2p | yes |
| 80035B50 | 176 | drawing | `wall_light_07` | lights the wall around type 0x07 | object_tables_init | yes |
| 80035C00 | 672 | gameplay | `termite_bolt` | type 0x18: lights the wall and builds the lightning links | object_tables_init | yes |
| 80035EA0 | 196 | drawing | `wall_light_32` | lights the wall around type 0x32 | object_tables_init | yes |
| 80035F64 | 448 | drawing | `wall_light_51` | lights the wall around type 0x51 | object_tables_init | yes |
| 80036124 | 224 | drawing | `wall_light_31` | lights the wall around type 0x31 | object_tables_init |  |
| 80036204 | 324 | drawing | `wall_light_4d` | lights the wall around types 0x4D, 0x4E, 0x5B, 0x5C, 0x72 | wall_light_63, object_tables_init | yes |
| 80036348 | 228 | drawing | `wall_light_6e` | lights the wall around types 0x6E, 0x75 | object_tables_init | yes |
| 8003642C | 344 | drawing | `wall_light_63` | lights the wall around type 0x63 | object_tables_init | yes |
| 80036584 | 476 | drawing | `wall_light_5a` | lights the wall around type 0x5A | object_tables_init |  |
| 80036760 | 676 | drawing | `wall_light_4b` | lights the wall around type 0x4B | object_tables_init |  |
| 80036A04 | 120 | drawing | `wall_light_47` | lights the wall around type 0x47 | object_tables_init | yes |
| 80036A7C | 216 | drawing | `wall_light_46` | lights the wall around type 0x46 | object_tables_init | yes |
| 80036B54 | 220 | drawing | `wall_light_59` | lights the wall around type 0x59 | object_tables_init | yes |
| 80036C30 | 220 | drawing | `wall_light_49` | lights the wall around type 0x49 | object_tables_init | yes |
| 80036D0C | 104 | drawing | `wall_light_53` | lights the wall around types 0x53, 0x54 | object_tables_init | yes |
| 80036D74 | 164 | drawing | `wall_light_55` | lights the wall around type 0x55 | object_tables_init | yes |
| 80036E18 | 140 | drawing | `wall_light_12` | lights the wall around type 0x12 | object_tables_init | yes |
| 80036EA4 | 332 | drawing | `wall_light_36` | lights the wall around type 0x36 | object_tables_init | yes |
| 80036FF0 | 252 | drawing | `wall_light_25` | lights the wall around type 0x25 | object_tables_init | yes |
| 800370EC | 324 | drawing | `wall_light_5e` | lights the wall around types 0x5E, 0x66 | object_tables_init | yes |
| 80037230 | 32 | drawing | `wall_light_6b` | lights or darkens the wall around types 0x6B | object_tables_init | yes |
| 80037250 | 32 | drawing | `wall_light_21` | lights or darkens the wall around types 0x21 | object_tables_init | yes |
| 80037270 | 188 | drawing | `wall_light_74` | lights or darkens the wall around types 0x74 | object_tables_init | yes |
| 8003732C | 92 | drawing | `wall_light_27` | lights or darkens the wall around types 0x27 | object_tables_init | yes |
| 80037388 | 212 | drawing | `wall_light_23` | lights the wall around type 0x23 | object_tables_init | yes |
| 8003745C | 324 | drawing | `wall_light_24` | lights the wall around type 0x24 | object_tables_init |  |
| 800375A0 | 328 | drawing | `wall_light_05` | lights the wall around types 0x05, 0x06, 0x34 | object_tables_init | yes |
| 800376E8 | 272 | drawing | `wall_light_3f` | lights the wall around type 0x3F | object_tables_init | yes |
| 800377F8 | 460 | drawing | `wall_light_42` | lights the wall around type 0x42 | object_tables_init |  |
| 800379C4 | 68 | drawing | `wall_light_1b` | lights or darkens the wall around types 0x1B | object_tables_init | yes |
| 80037A08 | 208 | drawing | `wall_light_70` | lights the wall around type 0x70 | object_tables_init | yes |
| 80037AD8 | 288 | drawing | `wall_light_43` | lights the wall around type 0x43 | object_tables_init | yes |
| 80037BF8 | 572 | drawing | `wall_light_52` | lights the wall around type 0x52 | object_tables_init | yes |
| 80037E34 | 476 | drawing | `wall_light_4a` | lights the wall around type 0x4A | object_tables_init | yes |
| 80038010 | 632 | drawing | `wall_light_48` | lights the wall around type 0x48 | object_tables_init | yes |
| 80038288 | 172 | drawing | `wall_shadow_0f` | darkens the wall around type 0x0F; the butterfly shoots from here | object_tables_init | yes |
| 80038334 | 232 | drawing | `wall_shadow_0b` | darkens the wall around type 0x0B; blue beetles shoot from here | object_tables_init | yes |
| 8003841C | 256 | drawing | `wall_shadow_17` | darkens the wall around type 0x17; ants shoot from here | object_tables_init | yes |
| 8003851C | 64 | drawing | `wall_light_11` | lights or darkens the wall around types 0x11, 0x19 | object_tables_init | yes |
| 8003855C | 192 | drawing | `wall_light_0c` | lights or darkens the wall around types 0x0C, 0x22, 0x26, 0x6D | termite_bolt, wall_light_1b, wall_shadow_0f, wall_shadow_0b and 3 more |  |
| 8003861C | 164 | drawing | `wall_light_09` | lights or darkens the wall around types 0x09, 0x0A, 0x14 | object_tables_init | yes |
| 800386C0 | 232 | drawing | `wall_shadow_1c` | darkens the wall around types 0x1C, 0x28, 0x2A, 0x2B, 0x2C, 0x2D, 0x37, 0x3D | wall_shadow_17, wall_light_13, wall_shadow_20, object_tables_init |  |
| 800387A8 | 168 | drawing | `wall_light_13` | lights or darkens the wall around types 0x13, 0x16 | object_tables_init | yes |
| 80038850 | 212 | drawing | `wall_shadow_20` | darkens the wall around type 0x20 | object_tables_init | yes |
| 80038924 | 304 | drawing | `wall_light_2e` | lights the wall around type 0x2E | object_tables_init | yes |
| 80038A54 | 184 | drawing | `wall_light_2f` | lights or darkens the wall around types 0x2F | object_tables_init | yes |
| 80038B0C | 56 | drawing | `wall_light_30` | lights or darkens the wall around types 0x30 | object_tables_init | yes |
| 80038B44 | 388 | drawing | `widow_offspring_light` | lights the wall around type 0x10 | object_tables_init | yes |
| 80038CC8 | 228 | drawing | `wall_light_58` | lights the wall around type 0x58 | object_tables_init | yes |
| 80038DAC | 116 | drawing | `wall_light_0d` | lights or darkens the wall around types 0x0D | object_tables_init | yes |
| 80038E20 | 108 | drawing | `wall_light_0e` | lights or darkens the wall around types 0x0E | object_tables_init | yes |
| 80038E8C | 108 | drawing | `wall_light_41` | lights or darkens the wall around types 0x41 | object_tables_init | yes |
| 80038EF8 | 404 | gameplay | `enemy_recycle_1p` | an enemy passed the ship: 36 rings on, new lane clear of lasers | objects_view_1p | yes |
| 8003908C | 196 | gameplay | `spawn_z_behind` |  | object_killed | yes |
| 80039150 | 264 | gameplay | `spawn_z_ahead` | camera + 26 rings, for either view | objects_step, enemy_recycle_2p, caterpillar_recycle_2p | yes |
| 80039258 | 432 | gameplay | `enemy_recycle_2p` |  | objects_view_2p | yes |
| 80039408 | 416 | gameplay | `caterpillar_recycle_1p` | grows one segment | objects_view_1p | yes |
| 800395A8 | 580 | gameplay | `caterpillar_recycle_2p` |  | objects_view_2p | yes |
| 800397EC | 384 | gameplay | `ship_graze` | spark and camera kick | objects_view_1p, objects_view_2p | yes |
| 8003996C | 596 | drawing | `panels_fade` | fades and copies 25 rings of panels | objects_view_1p, objects_view_2p |  |
| 80039BC0 | 468 | gameplay | `ship_contact_test` | direct hit or graze | objects_view_1p, objects_view_2p | yes |
| 80039D94 | 188 | gameplay | `disc_collect` |  | objects_view_1p, objects_view_2p | yes |
| 80039E50 | 1752 | gameplay | `objects_view_1p` | visible list, contact, recycling: one view | view_draw_1p, view_draw_2p, view_draw_entry |  |
| 8003A528 | 2096 | gameplay | `objects_view_2p` | the same for one split view | view_draw_1p, view_draw_2p, view_draw_entry |  |
| 8003AD58 | 400 | drawing | `wall_light_3a` | lights the wall around type 0x3A | object_tables_init | yes |
| 8003AEE8 | 240 | drawing | `wall_light_03` | lights the wall around type 0x03 | object_tables_init | yes |
| 8003AFD8 | 240 | drawing | `wall_light_04` | lights the wall around type 0x04 | object_tables_init | yes |
| 8003B0C8 | 328 | drawing | `wall_light_ship` | lights the wall around types 0x01, 0x02 | object_tables_init | yes |
| 8003B210 | 1396 | gameplay | `object_tables_init` | per-type light handler and help number | main |  |
| 8003B784 | 312 | gameplay | `crate_collect` |  | objects_view_1p, objects_view_2p | yes |
| 8003B8BC | 328 | gameplay | `mushroom_collect` |  | objects_view_1p, objects_view_2p | yes |
| 8003BA04 | 328 | gameplay | `coin_collect` |  | objects_view_1p, objects_view_2p | yes |
| 8003BB4C | 128 | gameplay | `widths_update` | turn rate, hit widths from the perimeter | level_reset, tube_morph_shape | yes |
| 8003BC10 | 276 | gameplay | `players_mode_init` |  | play_begin, level_init | yes |
| 8003BD24 | 500 | gameplay | `game_reset` | lives, score, stock for a new game | main, start_level_set, menus | yes |
| 8003BF58 | 1080 | gameplay | `pause_input` |  | frame_update_draw | yes |
| 8003C390 | 320 | gameplay | `popup_text` | one object per letter | objects_step, popup_number, popup_level, popup_life and 1 more | yes |
| 8003C4D0 | 116 | gameplay | `popup_number` |  | offspring_collect, ant_killed, caterpillar_bonus, object_killed | yes |
| 8003C544 | 116 | gameplay | `popup_level` |  | play_begin | yes |
| 8003C5B8 | 24 | gameplay | `game_over` |  | ship_hit | yes |
| 8003C5D0 | 464 | gameplay | `ant_killed` | new leader, or ant bonus | object_killed | yes |
| 8003C7A0 | 96 | gameplay | `popup_life` |  | score_add | yes |
| 8003C800 | 184 | gameplay | `split_lead_reset` |  | ship_hit | yes |
| 8003C8B8 | 1092 | gameplay | `ship_hit` | crash, lives, respawn | objects_view_1p, objects_view_2p | yes |
| 8003CCFC | 260 | gameplay | `mine_killed` | times for the scorpion bonus | object_killed | yes |
| 8003CE00 | 136 | gameplay | `caterpillar_split` |  | firewall_sweep, chain_shot_step, object_killed | yes |
| 8003CE88 | 244 | gameplay | `caterpillar_bonus` |  | object_killed | yes |
| 8003CF7C | 5504 | gameplay | `object_killed` | score, chain, bonuses, drops, speed target | firewall_sweep, orbit_shot_step, laser_step, zigzag_shot_step and 8 more |  |
| 8003E4FC | 1212 | drawing | `near_ring_draw_a` |  | view_draw_1p, view_draw_entry |  |
| 8003E9B8 | 2052 | drawing | `near_ring_draw_b` | clips against the camera | view_draw_1p, view_draw_entry |  |
| 8003F1BC | 484 | gameplay | `lane_lookup` | lane to angle, radius, facing | lane_lookup_blend, camera_step |  |
| 8003F3A0 | 248 | gameplay | `lane_lookup_blend` | between two rings | camera_step | yes |
| 8003F498 | 516 | gameplay | `bonus_step` | bonus stage: eggs and spinners | level_step | yes |
| 8003F69C | 80 | gameplay | `approach_capped` |  | split_speed_step | yes |
| 8003F6EC | 108 | gameplay | `split_speed_step` |  | level_step | yes |
| 8003F758 | 292 | gameplay | `level_step` | objects, speed, end of level | frame_update_draw | yes |
| 8003F87C | 3948 | gameplay | `camera_step` | five camera modes | view_draw_1p, view_draw_2p, view_draw_entry |  |
| 800407E8 | 772 | drawing | `ring_project` | cross-section to screen, ring scale, water | view_draw_1p, view_draw_2p, view_draw_entry |  |
| 80040AEC | 436 | gameplay | `path_advance` | next ring's matrix: Rx Ry Rz, then 512 forward | view_draw_1p, view_draw_2p, view_draw_entry |  |
| 80040D44 | 4756 | drawing | `view_draw_1p` | tube and objects, one view | frame_update_draw |  |
| 80041FD8 | 276 | drawing | `split_prim_a` |  | split_near_a, split_near_b, view_draw_2p | yes |
| 800420EC | 240 | drawing | `split_prim_b` |  | split_near_a | yes |
| 800421DC | 1292 | drawing | `split_near_a` |  | view_draw_2p |  |
| 800426E8 | 2264 | drawing | `split_near_b` |  | view_draw_2p |  |
| 80042FC0 | 4380 | drawing | `view_draw_2p` | during the fade-out, tube dissolving | frame_update_draw |  |
| 800440DC | 3640 | drawing | `view_draw_entry` | fly-in; starts play when it ends | frame_update_draw |  |
| 80044F14 | 576 | drawing | `split_map_draw` | two ships and eggs on the centre bar | frame_update_draw |  |
| 80045214 | 280 | drawing | `model_draw` | lit when the model has normals, else depth-cued | hud_frame, hud_weapons_draw, view_draw_1p, final_boss_draw and 9 more |  |
| 8004532C | 20800 | drawing | `model_draw_lit` |  | model_draw |  |
| 8004A46C | 5776 | drawing | `model_draw_unlit` |  | model_draw |  |
| 8004BB10 | 212 | sound | `cd_track_position` |  | music_step, file_read | yes |
| 8004BCE4 | 752 | sound | `sound_bank_upload` |  | sound_bank_load |  |
| 8004BFD4 | 316 | sound | `voice_alloc` |  | sound_ship, sound_pan, sound_note, 8004C424 and 4 more | yes |
| 8004C110 | 168 | sound | `sound_ship` |  | laser_fire_p1, laser_fire_p2, special_fire, player_step and 1 more | yes |
| 8004C1B8 | 336 | sound | `sound_pan` |  | wall_touch, ship_graze | yes |
| 8004C308 | 212 | sound | `sound_note` |  | sound_menu_a, 8004C400 | yes |
| 8004C3DC | 36 | sound | `sound_menu_a` |  | firefly_wall_step, offspring_collect, widow_offspring_light, disc_collect and 1 more | yes |
| 8004C4E0 | 36 | sound | `sound_menu` |  | frame_update_draw, options_menu_update, quit_prompt, help_popup and 9 more | yes |
| 8004C504 | 36 | sound | `sound_effect` |  | firefly_fly_step, special_fire, objects_step, coin_collect and 6 more | yes |
| 8004C528 | 108 | sound | `bonus_fall_sound` |  | frame_update_draw | yes |
| 8004C594 | 100 | sound | `chain_sound` |  | object_killed | yes |
| 8004C5F8 | 180 | sound | `bonus_sound` |  | life_add, ant_killed, caterpillar_bonus, object_killed | yes |
| 8004C6AC | 520 | sound | `explosion_sound` |  | chain_shot_step, object_killed | yes |
| 8004CA0C | 248 | sound | `music_track_start` |  | 8004CB04, music_select | yes |
| 8004CC34 | 592 | sound | `music_step` |  | sound_step | yes |
| 8004CEDC | 308 | sound | `music_select` |  | options_menu_update, music_step, music_init, page_sound | yes |
| 8004D12C | 148 | sound | `music_init` |  | main | yes |
| 8004D1C0 | 232 | sound | `ambient_set` |  | 8004D2A8, level_init, attract_leave, tutorial_leave and 3 more | yes |
| 8004D2EC | 60 | sound | `sound_detach` |  | objects_step, objects_view_1p, objects_view_2p, object_killed | yes |
| 8004D384 | 936 | sound | `sound_step` | volumes, moving voices, music | frame_update_draw, pause_toggle, credits_run | yes |
| 8004D72C | 676 | sound | `sound_attach` |  | final_boss_step, wasp_step, fly_step, mushroom_collect and 2 more | yes |
| 8004D9D0 | 392 | sound | `enemy_shot_sound` |  | enemy_fire | yes |
| 8004DB58 | 736 | sound | `sound_at_object` | level and pan by distance | colorado_step, termite_dead_step, termite_step, tarantula_fire and 14 more | yes |
| 8004DE38 | 316 | gameplay | `pause_toggle` |  | main, quit_prompt, pause_input, music_step and 2 more | yes |
| 8004DF74 | 556 | drawing | `fx_offspring` | type 0x64 | objects_draw |  |
| 8004E1A0 | 1768 | drawing | `fx_ladybug_burst` | type 0x63 | objects_draw |  |
| 8004E888 | 704 | drawing | `fx_boss_burst` | type 0x5C | objects_draw |  |
| 8004EB48 | 712 | drawing | `fx_engine` | ship flame | objects_draw, page_ship_select |  |
| 8004EE10 | 744 | drawing | `fx_trail` |  | objects_draw | yes |
| 8004F0F8 | 296 | drawing | `fx_ring_small` | types 0x5F, 0x61 | objects_draw |  |
| 8004F220 | 364 | drawing | `fx_louse_dust` | type 0x6F | objects_draw |  |
| 8004F38C | 544 | drawing | `fx_louse_burst` | type 0x70 | objects_draw |  |
| 8004F5AC | 948 | drawing | `fx_ring` | types 0x55, 0x72 | objects_draw |  |
| 8004F960 | 520 | drawing | `fx_web_burst` | type 0x5F | objects_draw |  |
| 8004FB68 | 532 | drawing | `fx_mosquito_burst` | type 0x53 | objects_draw |  |
| 8004FD7C | 1028 | drawing | `fx_wasp_burst` | type 0x58 | objects_draw |  |
| 80050180 | 844 | drawing | `fx_tarantula_burst` | type 0x59 | 800504CC |  |
| 80050538 | 896 | drawing | `fx_chain_hit` | type 0x52 | objects_draw |  |
| 800508B8 | 496 | drawing | `fx_flash` | type 0x57 | objects_draw |  |
| 80050AA8 | 528 | drawing | `fx_spray` | type 0x5D | objects_draw |  |
| 80050CB8 | 608 | drawing | `fx_homing_hit` | type 0x5B | objects_draw |  |
| 80050F18 | 284 | drawing | `fx_beam` | type 0x51 | objects_draw | yes |
| 80051034 | 360 | gameplay | `popup_glyphs` | text to big-letter models | popup_text | yes |
| 8005119C | 660 | drawing | `popup_letter_draw` | type 0x49 | objects_draw |  |
| 80051430 | 1236 | drawing | `fx_coin_taken` | type 0x4C | objects_draw |  |
| 80051904 | 1080 | drawing | `firewall_draw` | type 0x48 | objects_draw |  |
| 80051D88 | 1708 | drawing | `fx_crash_ring` | type 0x4B | objects_draw |  |
| 80052434 | 896 | drawing | `zigzag_shot_draw` | type 0x4A | objects_draw |  |
| 800527B4 | 1204 | drawing | `glow_draw` |  | objects_draw, page_level_bonus, page_features |  |
| 80052C68 | 332 | drawing | `fx_firefly_light` | type 0x30 | objects_draw |  |
| 80052DB4 | 388 | drawing | `fx_ant_burst` | type 0x65 | objects_draw |  |
| 80052F38 | 1244 | drawing | `crate_draw` | type 0x25 | objects_draw |  |
| 80053414 | 292 | drawing | `web_thread_draw` | type 0x6A | objects_draw |  |
| 80053538 | 528 | drawing | `fx_beam_hit` | type 0x68 | objects_draw |  |
| 80053748 | 608 | drawing | `fx_disc_hit` | type 0x69 | objects_draw |  |
| 800539A8 | 456 | drawing | `fx_crate_shot` | type 0x67 | objects_draw |  |
| 80053B70 | 456 | drawing | `fx_caterpillar_burst` | type 0x38 | objects_draw |  |
| 80053D38 | 704 | drawing | `fx_orbit_hit` | type 0x6C | objects_draw |  |
| 80053FF8 | 360 | drawing | `acid_draw` | type 0x27 | objects_draw |  |
| 80054160 | 1392 | drawing | `fx_egg_burst` | type 0x75 | objects_draw |  |
| 800546D0 | 1184 | drawing | `fx_boss_hit` | type 0x4D | objects_draw |  |
| 80054B70 | 784 | drawing | `termite_bolt_draw` | type 0x1E | objects_draw |  |
| 80054E80 | 784 | drawing | `fx_fly_burst` | type 0x6E | objects_draw |  |
| 80055190 | 260 | drawing | `fx_web_open` | type 0x71 | objects_draw | yes |
| 80055294 | 252 | loading | `file_find` |  | 80055390 | yes |
| 800553FC | 200 | loading | `tim_upload` |  | tims_upload | yes |
| 800554C4 | 192 | loading | `tims_upload` |  | main, level_parse | yes |
| 800555C8 | 1096 | loading | `file_read` | reads a disc file, shows Loading | load_checked, main, sound_bank_load, text_and_models_load | yes |
| 80055AD8 | 340 | loading | `cd_read_callback` |  | pointer or none | yes |
| 80055C2C | 2576 | loading | `tmd_prepare` | fixes pointers, groups packets by kind | main |  |
| 800566D4 | 28 | gameplay | `sin_4096` |  | crash_blast_step, tube_pulse_base, tube_wobble_shape, beetle_legs and 6 more | yes |
| 8005670C | 160 | gameplay | `atan2_4096` | atan2(x, y) in 4096ths, 0 along +y | ring_table_base, ring_table_other | yes |
| 800567DC | 1200 | front end | `text_format` | sprintf subset | 800567AC |  |
| 80056CEC | 4516 | drawing | `model_draw_exploding` |  | objects_draw |  |
| 80057E90 | 2184 | drawing | `model_draw_flash` |  | 80059C48, objects_draw |  |
| 80058718 | 1028 | drawing | `shield_draw` |  | ship_shield_draw |  |
| 80058B1C | 1580 | drawing | `model_draw_glow` |  | objects_draw |  |
| 80059194 | 2740 | drawing | `final_boss_draw` | type 0x20 | objects_draw |  |
| 80059CCC | 240 | drawing | `matrix_scale_columns` |  | ship_shield_draw, objects_draw, menu_insect_draw, title_backdrop | yes |
| 80059DBC | 356 | drawing | `light_matrix_set` | light directions into model space | hud_weapons_draw, final_boss_draw, objects_draw, page_level_bonus and 4 more |  |
| 80059F20 | 368 | drawing | `light_matrix_ship` | the same, plus engine glow colour | objects_draw |  |
| 8005A090 | 484 | gameplay | `lane_lookup_draw` | same code as 8003F1BC | lane_lookup_blend_draw, objects_draw |  |
| 8005A274 | 248 | gameplay | `lane_lookup_blend_draw` | same code as 8003F3A0 | objects_draw | yes |
| 8005A36C | 152 | gameplay | `lane_radius` |  | packet_levels, objects_draw | yes |
| 8005A404 | 316 | drawing | `wasp_wings` |  | objects_draw, menu_insect_draw, title_backdrop |  |
| 8005A540 | 308 | drawing | `fly_wings` |  | objects_draw, menu_insect_draw | yes |
| 8005A674 | 276 | drawing | `mosquito_wings` |  | objects_draw, menu_insect_draw |  |
| 8005A788 | 228 | drawing | `firefly_wings` |  | objects_draw | yes |
| 8005A8A4 | 260 | drawing | `butterfly_wings` |  | objects_draw, menu_insect_draw | yes |
| 8005A9A8 | 376 | drawing | `colorado_shell` |  | objects_draw, menu_insect_draw | yes |
| 8005AB20 | 524 | drawing | `packet_levels` |  | objects_draw | yes |
| 8005AD68 | 320 | drawing | `ship_shield_draw` |  | objects_draw |  |
| 8005AEA8 | 224 | drawing | `model_flash_offset` |  | objects_draw |  |
| 8005AF88 | 16756 | drawing | `objects_draw` | every object of one ring; places and animates by type | view_draw_1p, view_draw_2p, view_draw_entry |  |
| 8005F0FC | 1256 | drawing | `menu_insect_draw` |  | menu_insect_view |  |
| 8005F5E4 | 396 | drawing | `menu_insect_view` | the insect shown on a menu | frame_update_draw |  |
| 8005F770 | 660 | drawing | `text_draw_spaced` |  | page_ship_select | yes |
| 8005FA04 | 1760 | front end | `level_name_draw` |  | menus |  |
| 8006011C | 236 | gameplay | `drill_timer_reset` | also bonus pickup timers and stage flags | level_reset, play_begin | yes |
| 80060208 | 432 | gameplay | `play_begin` | entry finished: state 0 | view_draw_entry, attract_level_start | yes |
| 800603B8 | 204 | drawing | `screen_width_set` | 368 or 512 | level_init, level_ended, attract_level_start, title_enter |  |
| 80060484 | 832 | gameplay | `level_init` | options, players, limits, view distances | attract_level_start, menus | yes |
| 800607C4 | 272 | gameplay | `pad_config_apply` |  | menus, title_enter, 8006D4B0 | yes |
| 800608D4 | 32 | gameplay | `ships_to_floor` |  | start_level_set, menus | yes |
| 800608F4 | 60 | gameplay | `level_show` | request a tube and put the ships at its start | attract_leave, attract_level_start, menus, title_enter | yes |
| 80060930 | 1568 | drawing | `title_backdrop` | rotating logo | main |  |
| 80060F50 | 1180 | drawing | `title_backdrop_b` |  | title_backdrop |  |
| 800613EC | 1232 | drawing | `title_backdrop_c` |  | title_backdrop |  |
| 800618BC | 252 | front end | `high_scores_shown` |  | page_name_entry, menus | yes |
| 800619B8 | 664 | front end | `high_scores_draw` |  | menus |  |
| 80061C50 | 484 | drawing | `backdrop_sprites` |  | menu_footer_draw, menu_backdrop | yes |
| 80061EC0 | 1596 | drawing | `menu_backdrop` |  | menus |  |
| 800624FC | 1324 | drawing | `bonus_backdrop` |  | view_draw_1p, view_draw_2p, view_draw_entry, menus |  |
| 80062A28 | 800 | drawing | `text_draw_box` |  | message_draw, pad_missing, 8006302C, 800630A4 and 10 more | yes |
| 80062D48 | 308 | front end | `message_draw` |  | frame_update_draw | yes |
| 80062E7C | 432 | front end | `pad_missing` |  | frame_update_draw | yes |
| 80063218 | 2556 | front end | `page_level_bonus` | coins to firewalls or points | menus |  |
| 80063C14 | 132 | front end | `start_level_set` |  | menus | yes |
| 80063C98 | 64 | front end | `level_bonus_reset` |  | level_ended | yes |
| 80063CD8 | 128 | front end | `attract_leave` |  | title_backdrop | yes |
| 80063D58 | 160 | front end | `tutorial_leave` |  | frame_update_draw, help_popup, ship_hit, level_ended | yes |
| 80063DF8 | 96 | front end | `kill_bonus_reset` |  | level_ended | yes |
| 80063E58 | 1744 | front end | `page_kill_bonus` |  | menus |  |
| 80064528 | 104 | front end | `bonus_stage_open` |  | level_ended | yes |
| 8006464C | 196 | front end | `scores_insert` |  | after_game_over | yes |
| 80064710 | 216 | save | `session_store` | shared words for the end movie | main | yes |
| 800647E8 | 148 | front end | `after_game_over` |  | pause_overlay, session_restore | yes |
| 8006487C | 468 | save | `session_restore` |  | main | yes |
| 80064A50 | 1600 | front end | `page_name_entry` |  | menus |  |
| 80065090 | 772 | front end | `level_ended` | chooses kill bonus or bonus stage | frame_update_draw | yes |
| 80065394 | 4492 | front end | `page_ship_select` | shape, colours, custom paint | menus |  |
| 80066520 | 316 | front end | `page_disc_or_insert` |  | menus |  |
| 8006665C | 108 | front end | `ship_models_apply` |  | object_killed, level_init, players_reset, menus and 1 more | yes |
| 800666C8 | 280 | front end | `players_reset` |  | save_game_read | yes |
| 800667E0 | 888 | front end | `page_features` |  | menus |  |
| 80066B58 | 2420 | front end | `page_sound` |  | menus |  |
| 800674CC | 168 | front end | `attract_level_start` |  | save_game_read | yes |
| 80067574 | 168 | gameplay | `quit_hold` |  | frame_update_draw, menus | yes |
| 8006761C | 19696 | front end | `menus` | 30 pages, numbers in FLOW.md | frame_update_draw |  |
| 8006C30C | 452 | front end | `title_enter` |  | main, options_menu_update, quit_prompt, after_game_over and 2 more | yes |
| 8006C4D0 | 568 | drawing | `preview_prim_a` |  | tunnel_preview_draw |  |
| 8006C708 | 500 | drawing | `preview_prim_b` |  | tunnel_preview_draw |  |
| 8006C8FC | 436 | drawing | `preview_prim_c` |  | tunnel_preview_draw |  |
| 8006CAB0 | 1180 | drawing | `tunnel_preview_draw` |  | menus |  |
| 8006CF4C | 1136 | drawing | `ship_model_paint` | copies a ship with the player's colours | ship_models_paint |  |
| 8006D3BC | 204 | drawing | `ship_models_paint` |  | page_ship_select, ship_models_apply, 8006D488 | yes |
| 8006D4E8 | 320 | save | `card_block_write` |  | save_write_step | yes |
| 8006D804 | 236 | save | `card_wait` |  | 8006DC34, card_probe, save_load_step, save_list_step and 2 more | yes |
| 8006D9BC | 376 | save | `card_start` |  | main, 8006DC34 | yes |
| 8006DB34 | 256 | save | `card_stop` |  | main | yes |
| 8006DC80 | 352 | save | `card_probe` |  | 8006F508 | yes |
| 8006DE24 | 716 | save | `save_block_apply` |  | save_load_step, 8006F5B4 | yes |
| 8006E0F0 | 620 | save | `save_block_build` |  | session_store, save_write_step | yes |
| 8006E35C | 420 | save | `save_directory` |  | save_list_step | yes |
| 8006E500 | 384 | save | `save_game_read` |  | save_load_step | yes |
| 8006E680 | 536 | save | `save_load_step` |  | 8006F508 | yes |
| 8006E95C | 508 | save | `save_list_step` |  | 8006F508 | yes |
| 8006EB58 | 520 | save | `save_format_step` |  | 8006F508 | yes |
| 8006EEF0 | 1356 | save | `save_write_step` |  | 8006F508 | yes |
| 8006F644 | 652 | loading | `text_and_models_load` | language text, SHIP.TMD | main, level_request_run | yes |
| 8006F8D0 | 3592 | drawing | `ship_paint_view` |  | page_ship_select |  |
| 800706D8 | 316 | drawing | `text_message` |  | load_checked, file_read, 80070D30 | yes |
| 80070814 | 752 | drawing | `display_buffers_init` |  | 80070CD0 | yes |
| 80070B04 | 460 | loading | `loading_screen_step` |  | main |  |
| 80070D7C | 1552 | front end | `credits_draw` |  | credits_run |  |
| 8007138C | 740 | front end | `credits_run` |  | main | yes |
| 80071670 | 1312 | drawing | `starfield_draw` |  | starfields_draw |  |
| 80071B90 | 108 | drawing | `starfields_draw` |  | frame_update_draw | yes |
| 80071DBC | 376 | Sony library |  |  | load_checked, display_prime, main, sound_bank_upload and 24 more | yes |
| 80072180 | 216 | Sony library |  |  | pointer or none | yes |
| 80072258 | 464 | Sony library | `dispatch_interrupts_overlay` |  | 80072180 | yes |
| 80072428 | 328 | Sony library |  |  | pointer or none | yes |
| 800728E8 | 384 | Sony library |  |  | 8007289C | yes |
| 80072B6C | 372 | Sony library |  |  | main |  |
| 80072F50 | 284 | Sony library |  |  | 8007306C, 800730FC, 80073194, 800731F4 and 4 more | yes |
| 8007360C | 216 | Sony library |  |  | pointer or none | yes |
| 80073718 | 1076 | Sony library |  |  | display_prime, main, loading_screen_step, credits_run |  |
| 80073D4C | 504 | Sony library |  |  | pointer or none | yes |
| 80073F44 | 624 | Sony library |  |  | 8007354C, 8007360C | yes |
| 800743B8 | 224 | Sony library |  |  | pointer or none | yes |
| 80074498 | 560 | Sony library |  |  | pointer or none |  |
| 800746C8 | 572 | Sony library |  |  | pointer or none | yes |
| 80074904 | 640 | Sony library |  |  | pointer or none | yes |
| 80074C98 | 688 | Sony library |  |  | 80074C74 | yes |
| 80074F48 | 608 | Sony library |  |  | 80074C98, 800752F8, 80075A64 | yes |
| 800751A8 | 336 | Sony library |  |  | 80072B6C | yes |
| 800752F8 | 316 | Sony library |  |  | pointer or none | yes |
| 80075468 | 324 | Sony library |  |  | 800743B8, 800746C8, 80074904, 80074C98 and 5 more | yes |
| 8007564C | 236 | Sony library |  |  | pointer or none | yes |
| 80075738 | 236 | Sony library |  |  | pointer or none | yes |
| 80075824 | 324 | Sony library |  |  | pointer or none | yes |
| 80075968 | 252 | Sony library |  |  | pointer or none |  |
| 80075CFC | 508 | Sony library |  |  | fx_egg_burst, fx_boss_hit, final_boss_draw, objects_draw and 7 more |  |
| 80075EFC | 528 | Sony library |  |  | main, hud_weapons_draw, camera_step, path_advance and 9 more |  |
| 8007610C | 220 | Sony library |  |  | 80075B14 |  |
| 80076220 | 548 | Sony library |  |  | 800761FC |  |
| 8007644C | 252 | Sony library |  |  | main, file_read |  |
| 80076708 | 316 | Sony library |  |  | 8004CB74, 8004D038, 80055584, file_read and 3 more | yes |
| 80076844 | 308 | Sony library |  |  | 80078E3C, 8007909C, 80079168, 80079358 | yes |
| 80076978 | 332 | Sony library |  |  | 8004CE84, 8004D038, 80076220, 800793EC and 1 more | yes |
| 80076B68 | 260 | Sony library |  |  | 8004CB74, 80078AAC, 80078D48, 80079708 | yes |
| 80076CEC | 1372 | Sony library |  |  | 80077248, 800774C8, 80077790, 80078374 |  |
| 80077248 | 640 | Sony library | `cd_command_sync_overlay` |  | 800766A0, 80076978, 80077790, 80077E34 | yes |
| 800774C8 | 712 | Sony library |  |  | 800766C0 | yes |
| 80077790 | 1036 | Sony library |  |  | 80076708, 80076844, 80076978, 80077E34 |  |
| 80077C24 | 212 | Sony library |  |  | 80076604, 80077248, 800774C8, 80077790 and 1 more | yes |
| 80077CF8 | 240 | Sony library |  |  | 80076598 | yes |
| 80077E34 | 480 | Sony library |  |  | 80076598 | yes |
| 80078014 | 360 | Sony library | `CD_datasync` |  | 80076B48 | yes |
| 8007817C | 256 | Sony library |  |  | 80076AE4 | yes |
| 8007827C | 236 | Sony library |  |  | 80076B04 | yes |
| 80078374 | 216 | Sony library |  |  | 80077DE8, 80077E34 | yes |
| 8007844C | 728 | Sony library |  |  | music_step, file_find | yes |
| 80078744 | 708 | Sony library | `CD_newmedia` |  | 8007844C | yes |
| 80078AAC | 668 | Sony library |  |  | 8007844C | yes |
| 80078E3C | 608 | Sony library | `cd_read_data_ready_overlay` |  | 80079168 | yes |
| 8007909C | 204 | Sony library |  |  | 80078E3C, 80079168 | yes |
| 80079168 | 496 | Sony library |  |  | 80078E3C, 800793EC, 800794EC | yes |
| 800793EC | 256 | Sony library |  |  | 80055584, file_read, 80078D48 | yes |
| 800794EC | 200 | Sony library |  |  | 80055584, file_read, 80078D48 | yes |
| 800795EC | 284 | Sony library |  |  | music_step, file_read | yes |
| 80079708 | 328 | Sony library |  |  | pointer or none | yes |
| 8007985C | 232 | Sony library |  |  | 8007A52C | yes |
| 800799BC | 640 | Sony library |  |  | 8007985C | yes |
| 80079C3C | 448 | Sony library |  |  | 800799BC, 8007A1E0 | yes |
| 80079F60 | 640 | Sony library |  |  | 8007A1E0, 8007A264, 8007BACC |  |
| 8007A30C | 312 | Sony library |  |  | 8007BECC, 8007C40C |  |
| 8007A62C | 708 | Sony library |  |  | sound_bank_upload | yes |
| 8007A8FC | 768 | Sony library |  |  | 8007A62C | yes |
| 8007ABFC | 204 | Sony library |  |  | sound_bank_upload |  |
| 8007ADDC | 1236 | Sony library |  |  | 8004BBE4 |  |
| 8007B2BC | 1232 | Sony library |  |  | 8007ADDC | yes |
| 8007B80C | 700 | Sony library |  |  | 8007B7DC |  |
| 8007BACC | 404 | Sony library |  |  | 8004BBE4, 8004BC88, 8007ADDC | yes |
| 8007BC7C | 444 | Sony library |  |  | sound_ship, sound_pan, sound_note, 8004C424 and 7 more | yes |
| 8007C00C | 892 | Sony library | `spu_set_common_attributes` |  | 8004BBE4, 8004C8B4 | yes |
| 8007C40C | 1544 | Sony library |  |  | 8004BBE4, sound_ship, sound_pan, sound_note and 6 more |  |
| 8007CA98 | 312 | Sony library |  |  | 8007C40C | yes |
| 8007CBD0 | 296 | Sony library |  |  | pointer or none | yes |
| 8007CDF4 | 3900 | Sony library |  |  | 8007CDF4 |  |
| 8008C510 | 684 | Sony library |  |  | pointer or none |  |
| 8008DAEC | 504 | loading |  | unpacks a tube block | level_load |  |

## NEW.EXE

| Address | Bytes | Kind | Name | What it does | Called by | C |
|---|---|---|---|---|---|---|
| 80021668 | 388 | loading | `stream_interrupt` |  | pointer or none |  |
| 800217EC | 260 | loading | `movie_file_find` |  | movie_play | yes |
| 800218F0 | 380 | loading | `movie_files_locate` |  | main | yes |
| 80021A8C | 256 | drawing | `picture_upload` |  | picture_show | yes |
| 80021B8C | 236 | drawing |  |  | picture_show | yes |
| 80021C78 | 772 | drawing | `picture_show` | full-screen picture with fades | pointer or none |  |
| 80021F7C | 388 | loading | `main` | chooses the movies, then the title pictures | 80023550 | yes |
| 80022224 | 228 | loading | `movie_play` | one of CRYSTAL, FOX, N2OEND, N2O | main | yes |
| 80022350 | 824 | loading | `movie_loop` |  | movie_play | yes |
| 80022688 | 412 | loading | `movie_stream_open` |  | movie_play |  |
| 80022824 | 248 | loading | `movie_frame_get` |  | movie_loop | yes |
| 8002291C | 424 | loading | `movie_buffers_init` |  | main | yes |
| 80022BFC | 208 | loading | `pictures_upload` |  | 80022CCC | yes |
| 80022D8C | 224 | drawing | `licence_screen` |  | logo_sequence | yes |
| 80022EC8 | 412 | drawing | `logo_packets` |  | logo_frame, logo_sequence |  |
| 80023064 | 396 | drawing | `logo_packets_b` |  | pointer or none |  |
| 800231F0 | 240 | drawing | `logo_init` |  | logo_sequence | yes |
| 800232E0 | 268 | drawing | `logo_frame` |  | logo_sequence | yes |
| 800233EC | 356 | drawing | `logo_sequence` |  | main | yes |
| 800235BC | 232 | Sony library |  |  | pointer or none | yes |
| 80023D90 | 260 | Sony library |  |  | pointer or none | yes |
| 80023F3C | 372 | Sony library |  |  | main |  |
| 80024320 | 284 | Sony library |  |  | 8002443C, 800244CC, 80024564, 800245C4 and 4 more | yes |
| 800246DC | 200 | Sony library |  |  | pointer or none | yes |
| 800249DC | 216 | Sony library |  |  | pointer or none | yes |
| 80024AE8 | 1076 | Sony library |  |  | picture_show, movie_loop, licence_screen, logo_frame |  |
| 8002511C | 504 | Sony library |  |  | pointer or none | yes |
| 80025314 | 624 | Sony library |  |  | 80024940, 800249DC | yes |
| 80025788 | 224 | Sony library |  |  | pointer or none | yes |
| 80025868 | 560 | Sony library |  |  | pointer or none |  |
| 80025A98 | 284 | Sony library |  |  | pointer or none |  |
| 80025CD4 | 640 | Sony library |  |  | pointer or none |  |
| 80026068 | 688 | Sony library |  |  | 80026044 | yes |
| 80026318 | 608 | Sony library |  |  | 80026068, 800266C8, 80026E34 | yes |
| 80026578 | 336 | Sony library |  |  | 80023F3C | yes |
| 800266C8 | 316 | Sony library |  |  | pointer or none | yes |
| 80026838 | 324 | Sony library |  |  | 80025788, 80025A98, 80025CD4, 80026068 and 5 more | yes |
| 80026A1C | 236 | Sony library |  |  | pointer or none | yes |
| 80026B08 | 236 | Sony library |  |  | pointer or none | yes |
| 80026BF4 | 324 | Sony library |  |  | pointer or none | yes |
| 80026D38 | 252 | Sony library |  |  | pointer or none | yes |
| 80026F2C | 220 | Sony library |  |  | 80026EA4 |  |
| 8002700C | 376 | Sony library | `vsync_overlay_new` |  | picture_show, main, movie_play, movie_loop and 16 more | yes |
| 800273D0 | 216 | Sony library |  |  | pointer or none | yes |
| 800274A8 | 464 | Sony library |  |  | 800273D0 | yes |
| 80027678 | 328 | Sony library | `set_interrupt_callback_overlay` |  | pointer or none | yes |
| 80027AB8 | 384 | Sony library |  |  | 80027A6C |  |
| 80027D3C | 232 | Sony library |  |  | 80028A3C | yes |
| 80027EBC | 640 | Sony library |  |  | 80027D3C | yes |
| 8002813C | 448 | Sony library |  |  | 80027EBC, 800286E0 | yes |
| 80028460 | 640 | Sony library |  |  | 800286E0, 80028764 |  |
| 80028A5C | 840 | Sony library |  |  | 80022AC4 |  |
| 800291CC | 240 | Sony library |  |  | 80028F0C | yes |
| 800295CC | 868 | Sony library |  |  | movie_frame_get |  |
| 80029990 | 548 | Sony library |  |  | 8002996C |  |
| 80029BBC | 252 | Sony library |  |  | main, movie_play |  |
| 80029E68 | 316 | Sony library |  |  | 8002C4A8, 8002C8C8, 8002CD28 | yes |
| 80029FA4 | 308 | Sony library |  |  | 8002C59C, 8002C7FC, 8002C8C8, 8002CAB8 | yes |
| 8002A0D8 | 332 | Sony library |  |  | movie_play, movie_loop, movie_frame_get, 80022AC4 and 2 more | yes |
| 8002A2C8 | 260 | Sony library |  |  | 8002C20C, 8002C4A8, 8002CF68 | yes |
| 8002A44C | 1372 | Sony library |  |  | 8002AAF0, 8002AC28, 8002AEF0, 8002BAD4 |  |
| 8002A9A8 | 216 | Sony library |  |  | 80029E00, 8002A0D8, 8002AEF0, 8002B594 |  |
| 8002AC28 | 712 | Sony library | `cd_ready_overlay_new` |  | 80029E20 | yes |
| 8002AEF0 | 1036 | Sony library |  |  | 80029E68, 80029FA4, 8002A0D8, 8002B594 |  |
| 8002B384 | 212 | Sony library |  |  | 80029D64, 8002AA7C, 8002AC28, 8002AEF0 and 1 more | yes |
| 8002B458 | 240 | Sony library |  |  | 80029CF8 |  |
| 8002B594 | 480 | Sony library |  |  | 80029CF8 | yes |
| 8002B774 | 360 | Sony library | `cd_data_sync_overlay_new` |  | 8002A2A8 | yes |
| 8002B8DC | 256 | Sony library |  |  | 8002A244 | yes |
| 8002B9DC | 236 | Sony library |  |  | 8002A264 | yes |
| 8002BAD4 | 216 | Sony library |  |  | 8002B548, 8002B594 | yes |
| 8002BBAC | 728 | Sony library |  |  | movie_file_find, movie_files_locate | yes |
| 8002BEA4 | 708 | Sony library |  |  | 8002BBAC |  |
| 8002C20C | 668 | Sony library |  |  | 8002BBAC | yes |
| 8002C59C | 608 | Sony library |  |  | 8002C8C8 |  |
| 8002C7FC | 204 | Sony library |  |  | 8002C59C, 8002C8C8 | yes |
| 8002C8C8 | 496 | Sony library |  |  | 8002C59C, 8002CB4C, 8002CC4C | yes |
| 8002CB4C | 256 | Sony library |  |  | 8002C4A8 | yes |
| 8002CC4C | 200 | Sony library |  |  | 8002C4A8 | yes |
| 8002CD28 | 200 | Sony library |  |  | 80029BBC |  |
| 8002D22C | 2332 | Sony library | `cd_stream_interrupt_handler` |  | movie_stream_open, 8002CD28 | yes |
| 8002DB74 | 424 | Sony library |  |  | 8002D22C |  |
| 8002DDE4 | 1264 | Sony library |  |  | 8002EA94 |  |
| 8002E2D4 | 1984 | Sony library |  |  | pointer or none |  |
| 8002EA94 | 652 | Sony library |  |  | pointer or none |  |
<!-- /tables -->
