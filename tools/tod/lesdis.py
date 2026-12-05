"""Disassemble TOD event scripts (lesevtbl.bin etc.).  usage: lesdis.py FILE [ADDR COUNT]   (stage base 0x977400)"""
import struct, sys
NAMES = {}
for item in """00 invalid list|01 r1s09 list|02 r1s0a list|03 r1s0b list|04 r1s0c list|05 r2s09 list|06 r2s0a list|07 r2s0b list|08 r2s0c list|09 spawn09 list|0A spawn0a list|0B spawn0b list|0C spawn0c list|0D spawn0b_noskip list|0E set_table_2be0 24|0F set_list_8e40 list|10 set_ptr_1a14 list|11 set_ptr_34d8 list|12 set_list_8e40_r2 list|13 set_params_13 list|14 set_2bb4 8|15 set_8d4c 8|16 set_71d4 16|17 light_angle_task 16|18 light_angles 12|19 light_angles_b1 12|1A set_8e58 8|1B set_2c34 8|1C set_a090 8|1D set_8e50 8|1E set_8a78 8|1F set_a0f4 8|20 env_set env20|21 env_interp envi|22 env_stop 8|23 env_interp_frames envi|24 env_set_b1 env20|25 env_interp_b1 envi|26 env_stop_b1 8|27 env_interp_frames_b1 envi|28 section_preload 8|29 section_switch 8|2A invalid invalid|2B player_bonus 4|2C skippable 8|2D voice 8|2E sound_stop_if_skipping 4|2F set_5c48 8|30 cam_queue block30|31 cam_start 8|32 cam_start_ready 8|33 cam_set_state 12|34 invalid invalid|35 cam_roll 8|36 set_70f4 8|37 rail_force 8|38 sound 8|39 sound_repeat 16|3A sound_noskip 8|3B sound_repeat_noskip 16|3C invalid invalid|3D nop16 16|3E nop8 8|3F nop4 4|40 wait_queue 4|41 wait_camera 8|42 wait_frames 8|43 wait_7006 8|44 wait_enemies 8|45 wait_flag 8|46 wait_a0e8 8|47 wait_cam_ready 4|48 set_flag 8|49 pp_load_pol pp|4A pp_unload_pol pp|4B pp_spawn0b pp|4C invalid invalid|4D stage_reset 4|4E halt 4|4F next_variant 4|50 load_model 8|51 unload_model 8|52 load_pol 8|53 unload_pol 8|54 load_tex 8|55 unload_tex 8|56 load_mot 8|57 request_type9 8|58 flush_all 4|59 flush_lt8 4|5A flush_8_10 4|5B nop4 4|5C nop4 4|5D snd_load_pack 12|5E snd_free_pack 8|5F bgm 20|60 typing_challenge msg|61 typing_words 12|62 typing_countdown 12|63 typing_wait_challenge 8|64 typing_words1 12|65 typing_words2 12|66 typing_props 8|67 typing_clear_slots 4|68 typing_word_limits 12|69 typing_lesson lesson|6A typing_wait_lesson 8|6B typing_wait_count 8|6C cam1 block30|6D cam2 block30|6E branch1 8|6F branch2 8|70 checkpoint 4|71 retry_checkpoint 4|72 lesson_objects list|73 mode_branch 12|74 wait_result 8""".split('|'):
    p = item.split(); NAMES[int(p[0], 16)] = (p[1], p[2] if not p[2].isdigit() else int(p[2]))
BASE = 0x977400
def load(path):
    d = open(path, 'rb').read(); d = d[:len(d)//4*4]
    mem = {}
    for i in range(len(d)//4):
        w = struct.unpack_from('<I', d, 4*i)[0]
        if (w & 0xFFF80000) == 0x0CE80000: w = (w + 0xF3AC1A00) & 0xffffffff
        mem[BASE + 4*i] = w
    return mem
def length(m, a):
    op = m.get(a); 
    if op not in NAMES: return None
    k = NAMES[op][1]
    if isinstance(k, int): return k
    if k in ('list', 'pp'):
        end = 0xffffffff if k == 'list' else 0xfffffffe; n = 1
        while m.get(a+4*n) not in (end, None): n += 1
        return 4*(n+1)
    if k == 'env20': s = m.get(a+4); return 20 if s in (5, 9) else (12 if s is not None and s <= 10 else 8)
    if k == 'envi': s = m.get(a+4); return 16 if s is not None and s <= 10 else 8
    if k == 'block30':
        n = m.get(a+4); n = n-(1<<32) if n & 0x80000000 else n
        return int((n + ((n >> 31) & 15))/16)*4+8 if n >= 0 else None
    if k == 'msg':
        n = 5
        while True:
            if m.get(a+4*n) is None: return None
            if m[a+4*n] == 0xffffffff: return 4*(n+1)
            n += 2
    if k == 'lesson': return 8 if m.get(a+4) else 12
    return None
def dis(m, a, count=200):
    out = []
    for _ in range(count):
        n = length(m, a)
        if n is None: out.append((a, m.get(a), None)); break
        op = m[a]; out.append((a, op, [m.get(a+4*i) for i in range(1, n//4)]))
        a += n
        if op in (0x4e, 0x4f): break
    return out
def show(m, a, count=200):
    for a, op, args in dis(m, a, count):
        nm = NAMES.get(op, ('???',))[0]
        print('%08X %02X %-22s %s' % (a, op or 0, nm, ' '.join('%X' % x if x is not None else '?' for x in (args or []))))
if __name__ == '__main__':
    m = load(sys.argv[1])
    show(m, int(sys.argv[2], 16) if len(sys.argv) > 2 else 0x977440, int(sys.argv[3]) if len(sys.argv) > 3 else 100)
