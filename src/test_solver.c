#include "solver.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

static void expect(int cond, const char *msg) {
    if (!cond) {
        printf("FAIL: %s\n", msg);
        failures++;
    } else {
        printf("ok: %s\n", msg);
    }
}

static void set_rack(uint8_t slots[WR_RACKS][WR_SLOTS], int r, const int *codes, int n) {
    for (int s = 0; s < WR_SLOTS; s++) slots[r][s] = 0;
    for (int s = 0; s < n && s < WR_SLOTS; s++) slots[r][s] = (uint8_t)codes[s];
}

static int bottom_slot(const uint8_t rack[WR_SLOTS]) {
    for (int s = WR_SLOTS - 1; s >= 0; s--) {
        if (rack[s]) return s;
    }
    return -1;
}

/* Apply one move with the game rules: take the bottom-most weapon of src and place it at
   dst bottom + 1 (slot 0 if dst is empty); dst bottom must match. Returns the slot written, or -1. */
static int apply_move(uint8_t b[WR_RACKS][WR_SLOTS], const WrMove *m) {
    int src = m->src - 1;
    int dst = m->dst - 1;
    if (src < 0 || src >= WR_RACKS || dst < 0 || dst >= WR_RACKS || src == dst) return -1;
    int sb = bottom_slot(b[src]);
    if (sb < 0 || b[src][sb] != m->code) return -1;
    int db = bottom_slot(b[dst]);
    if (db >= WR_SLOTS - 1) return -1;
    if (db >= 0 && b[dst][db] != m->code) return -1;
    int place = db + 1;
    b[src][sb] = 0;
    b[dst][place] = (uint8_t)m->code;
    return place;
}

/* Replays all moves, checking each one changes only the two expected slots. */
static int replay_moves(const uint8_t start[WR_RACKS][WR_SLOTS], const WrSolveResult *res,
                        uint8_t out[WR_RACKS][WR_SLOTS], int *filled_hole) {
    uint8_t b[WR_RACKS][WR_SLOTS];
    uint8_t holes[WR_RACKS][WR_SLOTS];
    memcpy(b, start, sizeof(b));
    memset(holes, 0, sizeof(holes));
    for (int r = 0; r < WR_RACKS; r++) {
        int bot = bottom_slot(b[r]);
        for (int s = 0; s < bot; s++) holes[r][s] = (uint8_t)(b[r][s] == 0);
    }
    if (filled_hole) *filled_hole = 0;
    for (int i = 0; i < res->move_count; i++) {
        uint8_t before[WR_RACKS][WR_SLOTS];
        memcpy(before, b, sizeof(b));
        int src = res->moves[i].src - 1;
        int dst = res->moves[i].dst - 1;
        int sb = (src >= 0 && src < WR_RACKS) ? bottom_slot(b[src]) : -1;
        int place = apply_move(b, &res->moves[i]);
        if (place < 0) {
            printf("  illegal move %d: R%d%s>R%d\n", i + 1, res->moves[i].src,
                   wr_code_abbrev(res->moves[i].code), res->moves[i].dst);
            return 0;
        }
        for (int r = 0; r < WR_RACKS; r++) {
            for (int s = 0; s < WR_SLOTS; s++) {
                int changed = before[r][s] != b[r][s];
                int expected = (r == src && s == sb) || (r == dst && s == place);
                if (changed != expected) {
                    printf("  move %d touched unexpected slot R%d[%d]\n", i + 1, r + 1, s);
                    return 0;
                }
            }
        }
        if (holes[dst][place]) {
            if (filled_hole) *filled_hole = 1;
            holes[dst][place] = 0;
        }
    }
    memcpy(out, b, sizeof(b));
    return 1;
}

/* Paste must be "R<n><Sw|Sp|Ax>>R<n>" tokens joined by ", " and match the move list. */
static int paste_well_formed(const WrSolveResult *res) {
    const char *p = res->paste;
    for (int i = 0; i < res->move_count; i++) {
        char want[32];
        snprintf(want, sizeof(want), "%sR%d%s>R%d", i ? ", " : "", res->moves[i].src,
                 wr_code_abbrev(res->moves[i].code), res->moves[i].dst);
        size_t n = strlen(want);
        if (strncmp(p, want, n) != 0) return 0;
        if (res->moves[i].code < 1 || res->moves[i].code > 3) return 0;
        p += n;
    }
    return *p == 0;
}

int main(void) {
    uint8_t slots[WR_RACKS][WR_SLOTS];
    memset(slots, 0, sizeof(slots));
    WrSolveResult result;

    /* Already solved */
    {
        int r0[] = {1, 1, 1, 1};
        int r1[] = {2, 2, 2, 2};
        int r2[] = {3, 3, 3, 3};
        set_rack(slots, 0, r0, 4);
        set_rack(slots, 1, r1, 4);
        set_rack(slots, 2, r2, 4);
        set_rack(slots, 3, r0, 0);
        expect(wr_solve(slots, &result) && result.move_count == 0, "already solved");
    }

    /* One move */
    {
        int r0[] = {1, 1, 1, 1};
        int r1[] = {2, 2, 2, 2};
        int r2[] = {3, 3, 3};
        int r3[] = {3};
        set_rack(slots, 0, r0, 4);
        set_rack(slots, 1, r1, 4);
        set_rack(slots, 2, r2, 3);
        set_rack(slots, 3, r3, 1);
        expect(wr_solve(slots, &result) && result.move_count == 1, "one move count");
        expect(strcmp(result.paste, "R4Ax>R3") == 0, "one move paste");
    }

    /* Write-up sample is unsolvable once placement must match. */
    {
        int r0[] = {1, 2, 3};
        int r1[] = {2, 3, 3, 1};
        int r2[] = {1, 2, 3};
        int r3[] = {1, 2};
        set_rack(slots, 0, r0, 3);
        set_rack(slots, 1, r1, 4);
        set_rack(slots, 2, r2, 3);
        set_rack(slots, 3, r3, 2);
        expect(!wr_solve(slots, &result), "writeup sample unsolvable");
    }

    /* Solvable match-rule layout */
    {
        int r0[] = {1, 1, 2, 2}; /* Sw Sw Sp Sp */
        int r1[] = {2, 2, 1, 1}; /* Sp Sp Sw Sw */
        int r2[] = {3, 3, 3, 3};
        set_rack(slots, 0, r0, 4);
        set_rack(slots, 1, r1, 4);
        set_rack(slots, 2, r2, 4);
        set_rack(slots, 3, r0, 0);
        expect(wr_solve(slots, &result), "match layout solves");
        expect(result.move_count > 0, "match layout has moves");
        expect(wr_is_goal(wr_pack(result.final_board)), "match layout final is goal");
        printf("  match moves=%d solve_ms=%.1f paste=%s\n", result.move_count, result.solve_ms,
               result.paste);
    }

    /* Bad counts */
    {
        int r0[] = {1, 1};
        int r1[] = {2};
        int r2[] = {3};
        set_rack(slots, 0, r0, 2);
        set_rack(slots, 1, r1, 1);
        set_rack(slots, 2, r2, 1);
        set_rack(slots, 3, r0, 0);
        expect(!wr_solve(slots, &result), "bad counts rejected");
    }

    /* Holes: empty slots above occupied bottoms stay empty until a lower piece leaves. */
    {
        uint8_t start[WR_RACKS][WR_SLOTS] = {
            {1, 0, 3, 0}, /* Sw __ Ax __ */
            {2, 0, 1, 0}, /* Sp __ Sw __ */
            {1, 2, 2, 2}, /* Sw Sp Sp Sp */
            {3, 3, 3, 1}, /* Ax Ax Ax Sw */
        };
        uint8_t end[WR_RACKS][WR_SLOTS];
        int filled_hole = 0;
        int ok = wr_solve(start, &result);
        expect(ok && result.ok, "holes board solves");
        expect(result.move_count > 0, "holes board has moves");
        expect(ok && replay_moves(start, &result, end, &filled_hole), "holes board replays legally");
        expect(filled_hole, "holes board fills an original hole after lower pieces leave");
        expect(wr_is_goal(wr_pack(end)), "holes board replay ends on goal");
        expect(memcmp(end, result.final_board, sizeof(end)) == 0, "holes board replay matches final_board");
        expect(paste_well_formed(&result), "holes board paste formatted");
        printf("  holes moves=%d paste=%s\n", result.move_count, result.paste);
    }

    /* Long board: shortest solution is 13 moves. */
    {
        uint8_t start[WR_RACKS][WR_SLOTS] = {
            {0, 0, 0, 0},
            {3, 2, 3, 1}, /* Ax Sp Ax Sw */
            {2, 1, 3, 1}, /* Sp Sw Ax Sw */
            {1, 3, 2, 2}, /* Sw Ax Sp Sp */
        };
        uint8_t end[WR_RACKS][WR_SLOTS];
        int ok = wr_solve(start, &result);
        expect(ok && result.ok, "long board solves");
        expect(result.move_count >= 10, "long board needs >= 10 moves");
        expect(ok && replay_moves(start, &result, end, NULL), "long board replays legally");
        expect(wr_is_goal(wr_pack(end)), "long board replay ends on goal");
        expect(result.paste[0] != 0, "long board paste non-empty");
        expect(paste_well_formed(&result), "long board paste comma-space formatted");
        printf("  long moves=%d solve_ms=%.1f paste=%s\n", result.move_count, result.solve_ms,
               result.paste);
    }

    if (failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("All tests passed.\n");
    return 0;
}
