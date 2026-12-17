/* Allocator gap scan from the mem.3 diagnostic. Observations only, every address bounded.
   0x635a8 rounds (previous last word + 44) up to requested alignment. */
static u32 largest_gap(u32 *nodes)
{
    u32 head = RAM32(FW_MAIN_POOL + 0x70);
    u32 low = RAM32(FW_MAIN_POOL + 0x74);
    u32 high = RAM32(FW_MAIN_POOL + 0x78);
    *nodes = 0;
    if (low < 0x1a0000 || high != 0x800000 || head != low ||
        (low & 3) || low >= high - 80) return 0;
    u32 best = 0, p = head;
    for (u32 i = 0; i < 512; i++) {
        u32 next = RAM32(p);
        u32 last = RAM32(p + 36);
        if ((next | last) & 3 || next < p + 40 || next > high - 40 ||
            last < p + 36 || last >= next || RAM32(p) != next) return 0;
        u32 start = (last + 44 + 31) & ~31u;
        if (next > start && next - start > best) best = next - start;
        if (next == high - 40) {
            if (RAM32(next) || RAM32(FW_MAIN_POOL+0x70) != head) return 0;
            *nodes = i + 1;
            return best;
        }
        p = next;
    }
    return 0;
}
