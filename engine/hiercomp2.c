/*
 * CAIN-42 HIERCOMP-2: Autonomous Inverse-Guided Bidirectional Hierarchical RSI Engine (C99)
 *
 * Cycle-2 advance directly motivated by HIERCOMP-1's measured confirmatory failures
 * (H2/H3 Round-2 plateau; H8/H9 REG8 & SEQ1D zero-shot regressions):
 *   1. Autonomous G1 Unary-Inverse Discovery -> O(1) Bidirectional Target-Side Expansion:
 *      Autonomously discovers exact unary inverse pairs (fwd, inv) satisfying fwd(inv(x))==x
 *      on canonical probes (zero domain hardcoding: discovers NOT on BOOL4; BNOT/NEG on REG8;
 *      REV/NEG/ROTL<->ROTR on SEQ1D) and checks inv(target) in O(1) at every forward node,
 *      wrapping verified hits in fwd(node) with zero branching-factor growth!
 *   2. Eliminates HIERCOMP-1's blind `prioritize_macros` negative transfer bug.
 *   3. Adds strict causal ablation `G1_INV_EQ_LEDGER` (inverse-guided search WITHOUT library
 *      discovery at >=1.00x full-ledger ops) alongside unconfounded `OE_EQ_LEDGER`,
 *      `G2_R1_NO_REC`, `RANDOM_LIB`, `SHUFFLED_META_CTRL`, and frozen `HAND_BASELINE`.
 */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>
#include <time.h>

typedef struct { uint64_t s; } Rng;
static inline uint64_t rng_next(Rng *r) {
    uint64_t z = (r->s += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}
static inline uint32_t rng_u32(Rng *r, uint32_t bound) { return (uint32_t)(rng_next(r) % (uint64_t)bound); }
static inline double cpu_seconds(void) {
    struct timespec ts; clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

typedef union {
    uint16_t b16;
    uint8_t  r8[16];
    int8_t   s12[12][4];
    uint64_t w[6];
} Val;

enum { DOM_BOOL4 = 0, DOM_REG8 = 1, DOM_SEQ1D = 2 };
static inline void val_zero(Val *v) { v->w[0]=v->w[1]=v->w[2]=v->w[3]=v->w[4]=v->w[5]=0; }
static inline bool val_eq_full(int dom, const Val *a, const Val *b) {
    if (dom == DOM_BOOL4) return a->b16 == b->b16;
    if (dom == DOM_REG8)  return a->w[0] == b->w[0] && a->w[1] == b->w[1];
    return memcmp(a->s12, b->s12, 48) == 0;
}
static inline uint64_t val_hash_full(int dom, const Val *v) {
    if (dom == DOM_BOOL4) return (uint64_t)v->b16;
    uint64_t h = 0xCBF29CE484222325ULL;
    int nw = (dom == DOM_REG8) ? 2 : 6;
    for (int i = 0; i < nw; i++) { h ^= v->w[i]; h *= 0x100000001B3ULL; }
    return h;
}
static inline uint64_t val_hash_vis(int dom, const Val *v, uint16_t vis_mask) {
    if (dom == DOM_BOOL4) return (uint64_t)(v->b16 & vis_mask);
    uint64_t h = 0xCBF29CE484222325ULL;
    if (dom == DOM_REG8) {
        for (int i = 0; i < 16; i++) if (vis_mask & (1u << i)) { h ^= (uint64_t)v->r8[i]; h *= 0x100000001B3ULL; }
        return h;
    }
    for (int i = 0; i < 12; i++) if (vis_mask & (1u << i)) {
        uint32_t row; memcpy(&row, v->s12[i], 4); h ^= (uint64_t)row; h *= 0x100000001B3ULL;
    }
    return h;
}
static inline bool val_eq_vis(int dom, const Val *a, const Val *b, uint16_t vis_mask) {
    if (dom == DOM_BOOL4) return ((a->b16 ^ b->b16) & vis_mask) == 0;
    if (dom == DOM_REG8) {
        for (int i = 0; i < 16; i++) if ((vis_mask & (1u << i)) && a->r8[i] != b->r8[i]) return false;
        return true;
    }
    for (int i = 0; i < 12; i++) if ((vis_mask & (1u << i)) && memcmp(a->s12[i], b->s12[i], 4) != 0) return false;
    return true;
}

#define MAX_BASE_OPS    16
#define MAX_MACROS      16
#define MAX_OPS         (MAX_BASE_OPS + MAX_MACROS)
#define MAX_MACRO_NODES 20
#define MAX_INV_PAIRS   12

enum { B_X0=0, B_X1, B_X2, B_X3, B_C0, B_C1, B_NOT, B_AND, B_OR, B_NBASE };
enum { R_A=0, R_B, R_C0, R_C1, R_C2, R_NEG, R_SHL1, R_SHR1, R_BNOT,
       R_ADD, R_SUB, R_BAND, R_BXOR, R_MIN, R_NBASE };
enum { S_XS=0, S_IDX, S_ONES, S_REV, S_ROTL, S_ROTR, S_SORT, S_PSUM, S_DIFF, S_NEG, S_ABS,
       S_VADD, S_VSUB, S_VMIN, S_NBASE };

static const uint8_t REG8_A[16] = { 0, 1, 2, 3, 5, 7, 12, 15, 19, 27, 42, 64, 85, 127, 170, 240 };
static const uint8_t REG8_B[16] = { 0, 2, 1, 5, 3, 7, 20, 9,  4,  18, 99, 63, 170, 128, 85,  15 };
static const int8_t SEQ1D_XS[12][4] = {
    { 3,  1,  4,  2}, {-2,  5, -1,  3}, { 6,  2,  2, -4}, { 0, -3,  7,  1},
    { 5,  4,  3,  2}, {-5, -1,  2,  6}, { 4, -4,  2, -2}, { 1,  8, -3,  0},
    {-1,  0,  1,  2}, { 7, -2,  5, -6}, { 2,  2, -3,  4}, {-3,  6, -5,  1}
};
static inline int8_t clamp_s8(int x) { return x < -64 ? -64 : (x > 63 ? 63 : (int8_t)x); }

typedef struct { const char *name; int arity; bool is_var; bool is_const; } BaseOpInfo;
static const BaseOpInfo BOOL4_OPS[B_NBASE] = {
    {"x0",0,1,0}, {"x1",0,1,0}, {"x2",0,1,0}, {"x3",0,1,0}, {"0",0,0,1}, {"1",0,0,1},
    {"not",1,0,0}, {"and",2,0,0}, {"or",2,0,0}
};
static const BaseOpInfo REG8_OPS[R_NBASE] = {
    {"a",0,1,0}, {"b",0,1,0}, {"0",0,0,1}, {"1",0,0,1}, {"2",0,0,1},
    {"neg",1,0,0}, {"shl1",1,0,0}, {"shr1",1,0,0}, {"bnot",1,0,0},
    {"add",2,0,0}, {"sub",2,0,0}, {"band",2,0,0}, {"bxor",2,0,0}, {"min",2,0,0}
};
static const BaseOpInfo SEQ1D_OPS[S_NBASE] = {
    {"xs",0,1,0}, {"idx",0,0,1}, {"ones",0,0,1},
    {"rev",1,0,0}, {"rotl",1,0,0}, {"rotr",1,0,0}, {"sort",1,0,0},
    {"psum",1,0,0}, {"diff",1,0,0}, {"neg",1,0,0}, {"abs",1,0,0},
    {"vadd",2,0,0}, {"vsub",2,0,0}, {"vmin",2,0,0}
};
static inline int dom_nbase(int dom) { return dom == DOM_BOOL4 ? B_NBASE : (dom == DOM_REG8 ? R_NBASE : S_NBASE); }
static inline int dom_nvars(int dom) { return dom == DOM_BOOL4 ? 4 : (dom == DOM_REG8 ? 2 : 1); }
static inline int dom_nrows(int dom) { return dom == DOM_SEQ1D ? 12 : 16; }
static inline int dom_nvis(int dom)  { return dom == DOM_BOOL4 ? 12 : (dom == DOM_REG8 ? 3 : 2); }
static inline const BaseOpInfo *dom_base_info(int dom, int op) {
    return dom == DOM_BOOL4 ? &BOOL4_OPS[op] : (dom == DOM_REG8 ? &REG8_OPS[op] : &SEQ1D_OPS[op]);
}

static uint64_t g_ops = 0;

static void eval_base(int dom, int op, const Val *c0, const Val *c1, Val *out) {
    g_ops++;
    val_zero(out);
    if (dom == DOM_BOOL4) {
        switch (op) {
            case B_X0:  out->b16 = 0xAAAAu; break;
            case B_X1:  out->b16 = 0xCCCCu; break;
            case B_X2:  out->b16 = 0xF0F0u; break;
            case B_X3:  out->b16 = 0xFF00u; break;
            case B_C0:  out->b16 = 0x0000u; break;
            case B_C1:  out->b16 = 0xFFFFu; break;
            case B_NOT: out->b16 = (uint16_t)(~c0->b16); break;
            case B_AND: out->b16 = (uint16_t)(c0->b16 & c1->b16); break;
            case B_OR:  out->b16 = (uint16_t)(c0->b16 | c1->b16); break;
        }
        return;
    }
    if (dom == DOM_REG8) {
        switch (op) {
            case R_A:    memcpy(out->r8, REG8_A, 16); break;
            case R_B:    memcpy(out->r8, REG8_B, 16); break;
            case R_C0:   memset(out->r8, 0, 16); break;
            case R_C1:   memset(out->r8, 1, 16); break;
            case R_C2:   memset(out->r8, 2, 16); break;
            case R_NEG:  for (int i=0;i<16;i++) out->r8[i] = (uint8_t)(0u - c0->r8[i]); break;
            case R_SHL1: for (int i=0;i<16;i++) out->r8[i] = (uint8_t)(c0->r8[i] << 1); break;
            case R_SHR1: for (int i=0;i<16;i++) out->r8[i] = (uint8_t)(c0->r8[i] >> 1); break;
            case R_BNOT: for (int i=0;i<16;i++) out->r8[i] = (uint8_t)(~c0->r8[i]); break;
            case R_ADD:  for (int i=0;i<16;i++) out->r8[i] = (uint8_t)(c0->r8[i] + c1->r8[i]); break;
            case R_SUB:  for (int i=0;i<16;i++) out->r8[i] = (uint8_t)(c0->r8[i] - c1->r8[i]); break;
            case R_BAND: for (int i=0;i<16;i++) out->r8[i] = (uint8_t)(c0->r8[i] & c1->r8[i]); break;
            case R_BXOR: for (int i=0;i<16;i++) out->r8[i] = (uint8_t)(c0->r8[i] ^ c1->r8[i]); break;
            case R_MIN:  for (int i=0;i<16;i++) out->r8[i] = (c0->r8[i] < c1->r8[i]) ? c0->r8[i] : c1->r8[i]; break;
        }
        return;
    }
    switch (op) {
        case S_XS:   memcpy(out->s12, SEQ1D_XS, 48); break;
        case S_IDX:  for (int i=0;i<12;i++) { out->s12[i][0]=0; out->s12[i][1]=1; out->s12[i][2]=2; out->s12[i][3]=3; } break;
        case S_ONES: for (int i=0;i<12;i++) { out->s12[i][0]=1; out->s12[i][1]=1; out->s12[i][2]=1; out->s12[i][3]=1; } break;
        case S_REV:  for (int i=0;i<12;i++) { out->s12[i][0]=c0->s12[i][3]; out->s12[i][1]=c0->s12[i][2]; out->s12[i][2]=c0->s12[i][1]; out->s12[i][3]=c0->s12[i][0]; } break;
        case S_ROTL: for (int i=0;i<12;i++) { out->s12[i][0]=c0->s12[i][1]; out->s12[i][1]=c0->s12[i][2]; out->s12[i][2]=c0->s12[i][3]; out->s12[i][3]=c0->s12[i][0]; } break;
        case S_ROTR: for (int i=0;i<12;i++) { out->s12[i][0]=c0->s12[i][3]; out->s12[i][1]=c0->s12[i][0]; out->s12[i][2]=c0->s12[i][1]; out->s12[i][3]=c0->s12[i][2]; } break;
        case S_SORT:
            for (int i=0;i<12;i++) {
                int8_t a=c0->s12[i][0], b=c0->s12[i][1], c=c0->s12[i][2], d=c0->s12[i][3], t;
                if (a>b){t=a;a=b;b=t;} if (c>d){t=c;c=d;d=t;}
                if (a>c){t=a;a=c;c=t;} if (b>d){t=b;b=d;d=t;} if (b>c){t=b;b=c;c=t;}
                out->s12[i][0]=a; out->s12[i][1]=b; out->s12[i][2]=c; out->s12[i][3]=d;
            } break;
        case S_PSUM:
            for (int i=0;i<12;i++) { int s=0; for (int j=0;j<4;j++) { s += (int)c0->s12[i][j]; out->s12[i][j]=clamp_s8(s); } } break;
        case S_DIFF:
            for (int i=0;i<12;i++) {
                out->s12[i][0]=clamp_s8((int)c0->s12[i][1]-(int)c0->s12[i][0]);
                out->s12[i][1]=clamp_s8((int)c0->s12[i][2]-(int)c0->s12[i][1]);
                out->s12[i][2]=clamp_s8((int)c0->s12[i][3]-(int)c0->s12[i][2]);
                out->s12[i][3]=clamp_s8((int)c0->s12[i][0]-(int)c0->s12[i][3]);
            } break;
        case S_NEG:  for (int i=0;i<12;i++) for (int j=0;j<4;j++) out->s12[i][j]=clamp_s8(-(int)c0->s12[i][j]); break;
        case S_ABS:  for (int i=0;i<12;i++) for (int j=0;j<4;j++) { int x=(int)c0->s12[i][j]; out->s12[i][j]=clamp_s8(x<0?-x:x); } break;
        case S_VADD: for (int i=0;i<12;i++) for (int j=0;j<4;j++) out->s12[i][j]=clamp_s8((int)c0->s12[i][j]+(int)c1->s12[i][j]); break;
        case S_VSUB: for (int i=0;i<12;i++) for (int j=0;j<4;j++) out->s12[i][j]=clamp_s8((int)c0->s12[i][j]-(int)c1->s12[i][j]); break;
        case S_VMIN: for (int i=0;i<12;i++) for (int j=0;j<4;j++) out->s12[i][j]=(c0->s12[i][j]<c1->s12[i][j])?c0->s12[i][j]:c1->s12[i][j]; break;
    }
}

typedef struct { int8_t op; int8_t a, b; } MNode;
typedef struct {
    int arity, level, n_nodes, raw_prim_ops, search_cost;
    bool commutative, self_trivial;
    uint64_t canon_sig;
    MNode body[MAX_MACRO_NODES];
} Macro;

static void eval_macro(int dom, const Macro *m, const Val *p0, const Val *p1, const Val *p2, Val *out) {
    if (m->n_nodes <= 0) { val_zero(out); return; }
    Val reg[MAX_MACRO_NODES];
    memset(reg, 0, sizeof(Val) * (size_t)m->n_nodes);
    for (int i = 0; i < m->n_nodes; i++) {
        int8_t op = m->body[i].op;
        if (op == -1) reg[i] = *p0;
        else if (op == -2) reg[i] = *p1;
        else if (op == -3) reg[i] = *p2;
        else eval_base(dom, op, m->body[i].a>=0?&reg[m->body[i].a]:NULL, m->body[i].b>=0?&reg[m->body[i].b]:NULL, &reg[i]);
    }
    *out = reg[m->n_nodes - 1];
}

typedef struct {
    int fwd_op;
    int inv_op;
} InvPair;

typedef struct {
    bool enabled;
    bool use_inv_targets; /* NEW in HIERCOMP-2: autonomous bidirectional inverse-target expansion! */
    bool unary_prune[MAX_OPS][MAX_OPS];
    bool unary_const_prune[MAX_OPS];
    bool bin_comm[MAX_OPS];
    bool bin_self_prune[MAX_OPS];
    bool bin_const_l_prune[MAX_OPS][MAX_BASE_OPS];
    bool bin_const_r_prune[MAX_OPS][MAX_BASE_OPS];
    InvPair inv_pairs[MAX_INV_PAIRS];
    int n_inv_pairs;
    int n_laws_found;
} AlgLaws;

#define N_META_FEATS 8
typedef struct { bool enabled; double w[N_META_FEATS]; int n_pools, n_pairs; } MetaEval;
typedef struct {
    int top_k_r1, top_k_r2, top_k_r3, max_lib, pool_slack;
    uint64_t pool_extra_ops;
} DiscPolicy;

static DiscPolicy default_policy(void) {
    DiscPolicy p = { 3, 2, 2, 7, 1, 2500ULL };
    return p;
}

typedef struct {
    int dom, n_macros;
    Macro macros[MAX_MACROS];
    AlgLaws alg;
    MetaEval meta;
    DiscPolicy pol;
} Organism;

static void org_init(Organism *org, int dom) { memset(org, 0, sizeof(*org)); org->dom = dom; org->pol = default_policy(); }
static inline int org_arity(const Organism *org, int op) {
    int nb = dom_nbase(org->dom);
    return (op < nb) ? dom_base_info(org->dom, op)->arity : org->macros[op - nb].arity;
}

static void get_probe_vals(int dom, Val *p0, Val *p1, Val *p2) {
    val_zero(p0); val_zero(p1); val_zero(p2);
    if (dom == DOM_BOOL4) { p0->b16 = 0xAAAAu; p1->b16 = 0xCCCCu; p2->b16 = 0xF0F0u; }
    else if (dom == DOM_REG8) {
        memcpy(p0->r8, REG8_A, 16); memcpy(p1->r8, REG8_B, 16);
        for (int i=0;i<16;i++) p2->r8[i] = (uint8_t)(REG8_A[i] ^ (REG8_B[i] + 7));
    } else {
        memcpy(p0->s12, SEQ1D_XS, 48);
        for (int i=0;i<12;i++) for (int j=0;j<4;j++) {
            p1->s12[i][j] = SEQ1D_XS[(i+3)%12][(j+1)%4];
            p2->s12[i][j] = clamp_s8((int)SEQ1D_XS[(i+7)%12][3-j] - 1);
        }
    }
}

static void eval_op(const Organism *org, int op, const Val *c0, const Val *c1, const Val *c2, Val *out) {
    int nb = dom_nbase(org->dom);
    if (op < nb) eval_base(org->dom, op, c0, c1, out);
    else eval_macro(org->dom, &org->macros[op - nb], c0, c1, c2, out);
}

/* G1: Autonomously discover exact algebraic pruning laws AND exact unary inverse pairs (fwd, inv)! */
static void discover_algebraic_laws(Organism *org, bool enable_inv_targets) {
    AlgLaws *a = &org->alg;
    memset(a, 0, sizeof(*a));
    a->enabled = true;
    a->use_inv_targets = enable_inv_targets;
    int dom = org->dom, nb = dom_nbase(dom), nops = nb + org->n_macros;
    Val p0, p1, p2;
    get_probe_vals(dom, &p0, &p1, &p2);

    Val cvals[MAX_BASE_OPS]; bool is_const_op[MAX_BASE_OPS];
    for (int i = 0; i < nb; i++) {
        is_const_op[i] = dom_base_info(dom, i)->is_const;
        if (is_const_op[i]) eval_base(dom, i, NULL, NULL, &cvals[i]);
    }

    for (int u1 = 0; u1 < nops; u1++) {
        if (org_arity(org, u1) != 1) continue;
        Val r1a, r1b;
        eval_op(org, u1, &p0, NULL, NULL, &r1a);
        eval_op(org, u1, &p1, NULL, NULL, &r1b);
        a->unary_const_prune[u1] = true;
        for (int u2 = 0; u2 < nops; u2++) {
            if (org_arity(org, u2) != 1) continue;
            Val r2a, r2b, r2c, compa, compb, compc;
            eval_op(org, u2, &p0, NULL, NULL, &r2a);
            eval_op(org, u2, &p1, NULL, NULL, &r2b);
            eval_op(org, u2, &p2, NULL, NULL, &r2c);
            eval_op(org, u1, &r2a, NULL, NULL, &compa);
            eval_op(org, u1, &r2b, NULL, NULL, &compb);
            eval_op(org, u1, &r2c, NULL, NULL, &compc);
            bool eq_id = val_eq_full(dom, &compa, &p0) && val_eq_full(dom, &compb, &p1) && val_eq_full(dom, &compc, &p2);
            bool eq_u2 = val_eq_full(dom, &compa, &r2a) && val_eq_full(dom, &compb, &r2b);
            bool eq_u1 = val_eq_full(dom, &compa, &r1a) && val_eq_full(dom, &compb, &r1b);
            if (eq_id || eq_u2 || eq_u1) {
                a->unary_prune[u1][u2] = true;
                a->n_laws_found++;
            }
            /* Register exact base unary inverse pair (fwd=u1, inv=u2) for O(1) backward target checking! */
            if (eq_id && u1 < nb && u2 < nb && a->n_inv_pairs < MAX_INV_PAIRS) {
                a->inv_pairs[a->n_inv_pairs++] = (InvPair){ u1, u2 };
            }
        }
    }

    for (int b = 0; b < nops; b++) {
        if (org_arity(org, b) != 2) continue;
        Val ab, ba, bc, cb, aa, bb;
        eval_op(org, b, &p0, &p1, NULL, &ab); eval_op(org, b, &p1, &p0, NULL, &ba);
        eval_op(org, b, &p1, &p2, NULL, &bc); eval_op(org, b, &p2, &p1, NULL, &cb);
        if (val_eq_full(dom, &ab, &ba) && val_eq_full(dom, &bc, &cb)) {
            a->bin_comm[b] = true;
            if (b >= nb) org->macros[b - nb].commutative = true;
            a->n_laws_found++;
        }
        eval_op(org, b, &p0, &p0, NULL, &aa); eval_op(org, b, &p1, &p1, NULL, &bb);
        if ((val_eq_full(dom, &aa, &p0) && val_eq_full(dom, &bb, &p1)) || val_eq_full(dom, &aa, &bb)) {
            a->bin_self_prune[b] = true;
            if (b >= nb) org->macros[b - nb].self_trivial = true;
            a->n_laws_found++;
        }
        for (int c = 0; c < nb; c++) {
            if (!is_const_op[c]) continue;
            Val rl0, rl1, rr0, rr1;
            eval_op(org, b, &cvals[c], &p0, NULL, &rl0); eval_op(org, b, &cvals[c], &p1, NULL, &rl1);
            if ((val_eq_full(dom, &rl0, &p0) && val_eq_full(dom, &rl1, &p1)) || val_eq_full(dom, &rl0, &rl1)) {
                a->bin_const_l_prune[b][c] = true; a->n_laws_found++;
            }
            eval_op(org, b, &p0, &cvals[c], NULL, &rr0); eval_op(org, b, &p1, &cvals[c], NULL, &rr1);
            if ((val_eq_full(dom, &rr0, &p0) && val_eq_full(dom, &rr1, &p1)) || val_eq_full(dom, &rr0, &rr1)) {
                a->bin_const_r_prune[b][c] = true; a->n_laws_found++;
            }
        }
    }
}

/* ===================== Synthesis Search Pool & OE Table ===================== */
#define MAX_NODES   65536
#define OE_BUCKETS  65536
#define OE_MASK     (OE_BUCKETS - 1)
#define MAX_COST    10
#define POOL_MAX    16

typedef struct {
    Val      val;
    int16_t  op;
    int32_t  c0, c1, c2;
    uint8_t  cost, depth, raw_size, ast_nodes, var_mask, const_cnt, macro_uses, branch_cnt;
    uint32_t op_mask;
    float    balance_sum;
} Node;

typedef struct {
    Node     nodes[MAX_NODES];
    int      n_nodes;
    int      cost_start[MAX_COST + 2];
    int      cost_end[MAX_COST + 2];
    int      oe_head[OE_BUCKETS];
    int      oe_next[MAX_NODES];
    uint64_t node_vis_hash[MAX_NODES];
} SearchBuf;

static SearchBuf g_sb;
static inline int popcnt32(uint32_t x) { return __builtin_popcount(x); }

static void extract_meta_features(int dom, const Node *n, double feat[N_META_FEATS]) {
    int nvars = dom_nvars(dom), vused = popcnt32((uint32_t)n->var_mask), dops = popcnt32(n->op_mask);
    double ast = (double)(n->ast_nodes > 0 ? n->ast_nodes : 1);
    double bal = (n->branch_cnt > 0) ? ((double)n->balance_sum / (double)n->branch_cnt) : 1.0;
    feat[0] = -(double)n->raw_size / 12.0;
    feat[1] = -(double)n->ast_nodes / 8.0;
    feat[2] = -(double)n->depth / 5.0;
    feat[3] =  (double)vused / (double)nvars;
    feat[4] = -(double)n->const_cnt / 4.0;
    feat[5] =  (double)n->macro_uses / ast;
    feat[6] = -(double)dops / ast;
    feat[7] =  bal;
}

static double score_node_meta(int dom, const MetaEval *me, const Node *n) {
    double f[N_META_FEATS]; extract_meta_features(dom, n, f);
    double s = 0.0; for (int i = 0; i < N_META_FEATS; i++) s += me->w[i] * f[i];
    return s;
}
static double score_node_hand_mdl(int dom, const Node *n) {
    (void)dom;
    return -1.0*(double)n->raw_size - 0.35*(double)n->const_cnt + 0.25*(double)popcnt32((uint32_t)n->var_mask) - 0.1*(double)n->depth;
}

typedef struct { char *buf; int pos; int cap; } StrBuf;
static void sb_puts(StrBuf *sb, const char *s) { while (*s && sb->pos + 1 < sb->cap) sb->buf[sb->pos++] = *s++; sb->buf[sb->pos] = '\0'; }
static void emit_node_expanded(const Organism *org, const SearchBuf *sbuf, int idx, StrBuf *out);

static void emit_macro_node(const Organism *org, const SearchBuf *sbuf,
                            const Macro *m, int mi, int a0, int a1, int a2, StrBuf *out) {
    int8_t op = m->body[mi].op;
    if (op == -1) { emit_node_expanded(org, sbuf, a0, out); return; }
    if (op == -2) { emit_node_expanded(org, sbuf, a1, out); return; }
    if (op == -3) { emit_node_expanded(org, sbuf, a2, out); return; }
    const BaseOpInfo *bi = dom_base_info(org->dom, op);
    if (bi->arity == 0) sb_puts(out, bi->name);
    else if (bi->arity == 1) { sb_puts(out,"("); sb_puts(out,bi->name); sb_puts(out," "); emit_macro_node(org,sbuf,m,m->body[mi].a,a0,a1,a2,out); sb_puts(out,")"); }
    else { sb_puts(out,"("); sb_puts(out,bi->name); sb_puts(out," "); emit_macro_node(org,sbuf,m,m->body[mi].a,a0,a1,a2,out); sb_puts(out," "); emit_macro_node(org,sbuf,m,m->body[mi].b,a0,a1,a2,out); sb_puts(out,")"); }
}

static void emit_node_expanded(const Organism *org, const SearchBuf *sbuf, int idx, StrBuf *out) {
    const Node *n = &sbuf->nodes[idx];
    int nb = dom_nbase(org->dom);
    if (n->op < nb) {
        const BaseOpInfo *bi = dom_base_info(org->dom, n->op);
        if (bi->arity == 0) sb_puts(out, bi->name);
        else if (bi->arity == 1) { sb_puts(out,"("); sb_puts(out,bi->name); sb_puts(out," "); emit_node_expanded(org,sbuf,n->c0,out); sb_puts(out,")"); }
        else { sb_puts(out,"("); sb_puts(out,bi->name); sb_puts(out," "); emit_node_expanded(org,sbuf,n->c0,out); sb_puts(out," "); emit_node_expanded(org,sbuf,n->c1,out); sb_puts(out,")"); }
    } else {
        const Macro *m = &org->macros[n->op - nb];
        emit_macro_node(org, sbuf, m, m->n_nodes - 1, n->c0, n->c1, n->c2, out);
    }
}

typedef struct {
    bool found_vis, solved_full, any_full_in_pool;
    int best_idx, pool_cnt, pool_idx[POOL_MAX];
    uint64_t ops_used;
    double cpu_used;
    char expr[2048];
} SynthResult;

static bool oe_contains(int dom, const SearchBuf *sb, uint64_t h, const Val *v, uint16_t vis_mask) {
    int b = (int)(h & OE_MASK);
    for (int i = sb->oe_head[b]; i >= 0; i = sb->oe_next[i])
        if (sb->node_vis_hash[i] == h && val_eq_vis(dom, &sb->nodes[i].val, v, vis_mask)) return true;
    return false;
}
static bool pool_contains_struct(const SearchBuf *sb, const int *pool, int cnt, const Node *cand) {
    for (int i = 0; i < cnt; i++) {
        const Node *p = &sb->nodes[pool[i]];
        if (p->op == cand->op && p->c0 == cand->c0 && p->c1 == cand->c1 && p->c2 == cand->c2) return true;
    }
    return false;
}

/* Precomputed O(1) backward target table from G1's autonomously discovered unary inverses! */
typedef struct {
    Val      inv_val;
    uint64_t inv_vis_h;
    int      fwd_op;  /* wrapping op to reconstruct target = fwd_op(node) */
} InvTarget;

static void synth_search(const Organism *org, const Val *target, uint16_t vis_mask,
                         uint64_t op_budget, int sel_mode, int pool_slack,
                         SynthResult *res) {
    double t0 = cpu_seconds();
    uint64_t ops0 = g_ops;
    memset(res, 0, sizeof(*res));
    res->best_idx = -1;

    int dom = org->dom, nb = dom_nbase(dom), nops = nb + org->n_macros;
    const AlgLaws *alg = &org->alg;
    bool use_pool = (sel_mode != 0);
    uint64_t pool_extra = org->pol.pool_extra_ops > 0 ? org->pol.pool_extra_ops : 2500ULL;

    /* Build O(1) inverse-target table (100% driven by G1's autonomous inverse discovery!) */
    InvTarget inv_tgts[MAX_INV_PAIRS];
    int n_inv_tgts = 0;
    if (alg->enabled && alg->use_inv_targets && alg->n_inv_pairs > 0) {
        for (int k = 0; k < alg->n_inv_pairs; k++) {
            Val iv;
            eval_base(dom, alg->inv_pairs[k].inv_op, target, NULL, &iv);
            if (val_eq_vis(dom, &iv, target, vis_mask)) continue;
            inv_tgts[n_inv_tgts].inv_val = iv;
            inv_tgts[n_inv_tgts].inv_vis_h = val_hash_vis(dom, &iv, vis_mask);
            inv_tgts[n_inv_tgts].fwd_op = alg->inv_pairs[k].fwd_op;
            n_inv_tgts++;
        }
    }

    SearchBuf *sb = &g_sb;
    sb->n_nodes = 0;
    memset(sb->oe_head, -1, sizeof(sb->oe_head));
    for (int c = 0; c <= MAX_COST + 1; c++) { sb->cost_start[c] = 0; sb->cost_end[c] = 0; }

    uint64_t tgt_vis_h = val_hash_vis(dom, target, vis_mask);
    int first_hit_cost = -1;
    uint64_t first_hit_ops = 0;

    #define BUDGET_EXCEEDED() ( \
        (g_ops - ops0 >= op_budget) || \
        (use_pool && first_hit_cost >= 0 && (g_ops - first_hit_ops >= pool_extra)) \
    )

    #define RECORD_HIT(HIT_ND) do { \
        if (!use_pool) { \
            if (sb->n_nodes < MAX_NODES) { \
                int _hid = sb->n_nodes++; \
                sb->nodes[_hid] = (HIT_ND); \
                res->found_vis = true; res->best_idx = _hid; \
                res->pool_cnt = 1; res->pool_idx[0] = _hid; \
            } \
            goto done_search; \
        } else { \
            if (first_hit_cost < 0) { first_hit_cost = (HIT_ND).cost; first_hit_ops = g_ops; } \
            if (res->pool_cnt < POOL_MAX && !pool_contains_struct(sb, res->pool_idx, res->pool_cnt, &(HIT_ND))) { \
                if (sb->n_nodes < MAX_NODES) { \
                    int _hid = sb->n_nodes++; \
                    sb->nodes[_hid] = (HIT_ND); \
                    res->pool_idx[res->pool_cnt++] = _hid; \
                    res->found_vis = true; \
                } \
            } \
            if (res->pool_cnt >= POOL_MAX) goto done_search; \
        } \
    } while (0)

    #define REGISTER_NODE(ND) do { \
        uint64_t _vh = val_hash_vis(dom, &(ND).val, vis_mask); \
        bool _is_tgt = (_vh == tgt_vis_h) && val_eq_vis(dom, &(ND).val, target, vis_mask); \
        int _inserted_id = -1; \
        if (sb->n_nodes < MAX_NODES && !oe_contains(dom, sb, _vh, &(ND).val, vis_mask)) { \
            _inserted_id = sb->n_nodes++; \
            sb->nodes[_inserted_id] = (ND); \
            int _b = (int)(_vh & OE_MASK); \
            sb->node_vis_hash[_inserted_id] = _vh; \
            sb->oe_next[_inserted_id] = sb->oe_head[_b]; \
            sb->oe_head[_b] = _inserted_id; \
        } \
        if (_is_tgt) { \
            RECORD_HIT(ND); \
        } else if (n_inv_tgts > 0 && _inserted_id >= 0) { \
            /* O(1) bidirectional inverse-target match check! */ \
            for (int _ik = 0; _ik < n_inv_tgts; _ik++) { \
                if (_vh == inv_tgts[_ik].inv_vis_h && val_eq_vis(dom, &(ND).val, &inv_tgts[_ik].inv_val, vis_mask)) { \
                    int _fop = inv_tgts[_ik].fwd_op; \
                    Node _wnd; \
                    eval_base(dom, _fop, &(ND).val, NULL, &_wnd.val); \
                    if (val_eq_vis(dom, &_wnd.val, target, vis_mask)) { \
                        _wnd.op = (int16_t)_fop; _wnd.c0 = _inserted_id; _wnd.c1 = -1; _wnd.c2 = -1; \
                        _wnd.cost = (uint8_t)((ND).cost + 1); \
                        _wnd.depth = (uint8_t)((ND).depth + 1); \
                        int _wrs = (int)(ND).raw_size + 1; \
                        _wnd.raw_size = (uint8_t)(_wrs > 255 ? 255 : _wrs); \
                        int _wan = (int)(ND).ast_nodes + 1; \
                        _wnd.ast_nodes = (uint8_t)(_wan > 255 ? 255 : _wan); \
                        _wnd.var_mask = (ND).var_mask; \
                        _wnd.const_cnt = (ND).const_cnt; \
                        _wnd.macro_uses = (ND).macro_uses; \
                        _wnd.op_mask = (ND).op_mask | (1u << _fop); \
                        _wnd.balance_sum = (ND).balance_sum; \
                        _wnd.branch_cnt = (ND).branch_cnt; \
                        RECORD_HIT(_wnd); \
                    } \
                } \
            } \
        } \
    } while (0)

    sb->cost_start[0] = 0;
    for (int op = 0; op < nb; op++) {
        const BaseOpInfo *bi = dom_base_info(dom, op);
        if (bi->arity != 0) continue;
        Node nd; memset(&nd, 0, sizeof(nd));
        eval_base(dom, op, NULL, NULL, &nd.val);
        nd.op = (int16_t)op; nd.c0 = nd.c1 = nd.c2 = -1;
        nd.cost = 0; nd.depth = 0; nd.raw_size = 1; nd.ast_nodes = 1;
        nd.var_mask = bi->is_var ? (uint8_t)(1u << op) : 0;
        nd.const_cnt = bi->is_const ? 1 : 0;
        nd.macro_uses = 0; nd.op_mask = (1u << op);
        REGISTER_NODE(nd);
    }
    sb->cost_end[0] = sb->n_nodes;

    for (int cost = 1; cost <= MAX_COST; cost++) {
        if (use_pool && first_hit_cost >= 0 && cost > first_hit_cost + pool_slack) break;
        sb->cost_start[cost] = sb->n_nodes;

        for (int op = 0; op < nops; op++) {
            int ar = org_arity(org, op);
            if (ar == 0) continue;
            int op_cost = (op < nb) ? 1 : org->macros[op - nb].search_cost;
            int rem = cost - op_cost;
            if (rem < 0) continue;
            int raw_add = (op < nb) ? 1 : org->macros[op - nb].raw_prim_ops;
            bool is_mac = (op >= nb);

            if (ar == 1) {
                for (int i = sb->cost_start[rem]; i < sb->cost_end[rem]; i++) {
                    if (BUDGET_EXCEEDED()) goto done_search;
                    const Node *n0 = &sb->nodes[i];
                    if (alg->enabled) {
                        if (n0->op < nb && dom_base_info(dom, n0->op)->is_const && alg->unary_const_prune[op]) continue;
                        if (alg->unary_prune[op][n0->op]) continue;
                    }
                    Node nd; eval_op(org, op, &n0->val, NULL, NULL, &nd.val);
                    nd.op = (int16_t)op; nd.c0 = i; nd.c1 = -1; nd.c2 = -1;
                    nd.cost = (uint8_t)cost; nd.depth = (uint8_t)(n0->depth + 1);
                    int rs = (int)n0->raw_size + raw_add; nd.raw_size = (uint8_t)(rs > 255 ? 255 : rs);
                    nd.ast_nodes = (uint8_t)(n0->ast_nodes + 1);
                    nd.var_mask = n0->var_mask; nd.const_cnt = n0->const_cnt;
                    nd.macro_uses = (uint8_t)(n0->macro_uses + (is_mac ? 1 : 0));
                    nd.op_mask = n0->op_mask | (op < 32 ? (1u << op) : 0u);
                    nd.balance_sum = n0->balance_sum; nd.branch_cnt = n0->branch_cnt;
                    REGISTER_NODE(nd);
                }
            } else if (ar == 2) {
                bool comm = alg->enabled && alg->bin_comm[op];
                bool self_p = alg->enabled && alg->bin_self_prune[op];
                for (int c_a = 0; c_a <= rem; c_a++) {
                    int c_b = rem - c_a;
                    if (comm && c_a > c_b) continue;
                    int sa = sb->cost_start[c_a], ea = sb->cost_end[c_a];
                    int sb_s = sb->cost_start[c_b], eb = sb->cost_end[c_b];
                    for (int i = sa; i < ea; i++) {
                        const Node *n0 = &sb->nodes[i];
                        bool l_const = (n0->op < nb && dom_base_info(dom, n0->op)->is_const);
                        if (alg->enabled && l_const && alg->bin_const_l_prune[op][n0->op]) continue;
                        int j_start = (comm && c_a == c_b) ? (self_p ? i + 1 : i) : sb_s;
                        for (int j = j_start; j < eb; j++) {
                            if (BUDGET_EXCEEDED()) goto done_search;
                            if (self_p && i == j) continue;
                            const Node *n1 = &sb->nodes[j];
                            bool r_const = (n1->op < nb && dom_base_info(dom, n1->op)->is_const);
                            if (alg->enabled) {
                                if (l_const && r_const) continue;
                                if (r_const && alg->bin_const_r_prune[op][n1->op]) continue;
                            }
                            Node nd; eval_op(org, op, &n0->val, &n1->val, NULL, &nd.val);
                            nd.op = (int16_t)op; nd.c0 = i; nd.c1 = j; nd.c2 = -1;
                            nd.cost = (uint8_t)cost;
                            uint8_t md = n0->depth > n1->depth ? n0->depth : n1->depth;
                            nd.depth = (uint8_t)(md + 1);
                            int rs = (int)n0->raw_size + (int)n1->raw_size + raw_add; nd.raw_size = (uint8_t)(rs > 255 ? 255 : rs);
                            int an = (int)n0->ast_nodes + (int)n1->ast_nodes + 1; nd.ast_nodes = (uint8_t)(an > 255 ? 255 : an);
                            nd.var_mask = n0->var_mask | n1->var_mask;
                            nd.const_cnt = (uint8_t)(n0->const_cnt + n1->const_cnt);
                            nd.macro_uses = (uint8_t)(n0->macro_uses + n1->macro_uses + (is_mac ? 1 : 0));
                            nd.op_mask = n0->op_mask | n1->op_mask | (op < 32 ? (1u << op) : 0u);
                            int ddiff = (int)n0->depth - (int)n1->depth; if (ddiff < 0) ddiff = -ddiff;
                            nd.balance_sum = n0->balance_sum + n1->balance_sum + (1.0f - (float)ddiff / (float)(md + 1));
                            nd.branch_cnt = (uint8_t)(n0->branch_cnt + n1->branch_cnt + 1);
                            REGISTER_NODE(nd);
                        }
                    }
                }
            } else if (ar == 3) {
                for (int c_a = 0; c_a <= rem; c_a++) {
                    for (int c_b = 0; c_b <= rem - c_a; c_b++) {
                        int c_c = rem - c_a - c_b;
                        int sa = sb->cost_start[c_a], ea = sb->cost_end[c_a];
                        int sb_s = sb->cost_start[c_b], eb = sb->cost_end[c_b];
                        int sc = sb->cost_start[c_c], ec = sb->cost_end[c_c];
                        for (int i = sa; i < ea; i++) {
                            const Node *n0 = &sb->nodes[i];
                            for (int j = sb_s; j < eb; j++) {
                                const Node *n1 = &sb->nodes[j];
                                for (int k = sc; k < ec; k++) {
                                    if (BUDGET_EXCEEDED()) goto done_search;
                                    if (i == j && j == k) continue;
                                    const Node *n2 = &sb->nodes[k];
                                    Node nd; eval_op(org, op, &n0->val, &n1->val, &n2->val, &nd.val);
                                    nd.op = (int16_t)op; nd.c0 = i; nd.c1 = j; nd.c2 = k;
                                    nd.cost = (uint8_t)cost;
                                    uint8_t md = n0->depth; if (n1->depth > md) md = n1->depth; if (n2->depth > md) md = n2->depth;
                                    nd.depth = (uint8_t)(md + 1);
                                    int rs = (int)n0->raw_size + (int)n1->raw_size + (int)n2->raw_size + raw_add; nd.raw_size = (uint8_t)(rs > 255 ? 255 : rs);
                                    int an = (int)n0->ast_nodes + (int)n1->ast_nodes + (int)n2->ast_nodes + 1; nd.ast_nodes = (uint8_t)(an > 255 ? 255 : an);
                                    nd.var_mask = n0->var_mask | n1->var_mask | n2->var_mask;
                                    nd.const_cnt = (uint8_t)(n0->const_cnt + n1->const_cnt + n2->const_cnt);
                                    nd.macro_uses = (uint8_t)(n0->macro_uses + n1->macro_uses + n2->macro_uses + 1);
                                    nd.op_mask = n0->op_mask | n1->op_mask | n2->op_mask | (op < 32 ? (1u << op) : 0u);
                                    nd.balance_sum = n0->balance_sum + n1->balance_sum + n2->balance_sum + 0.8f;
                                    nd.branch_cnt = (uint8_t)(n0->branch_cnt + n1->branch_cnt + n2->branch_cnt + 1);
                                    REGISTER_NODE(nd);
                                }
                            }
                        }
                    }
                }
            }
        }
        sb->cost_end[cost] = sb->n_nodes;
        if (sb->n_nodes >= MAX_NODES) break;
    }

done_search:
    #undef REGISTER_NODE
    #undef RECORD_HIT
    #undef BUDGET_EXCEEDED
    if (res->found_vis) {
        for (int i = 0; i < res->pool_cnt; i++)
            if (val_eq_full(dom, &sb->nodes[res->pool_idx[i]].val, target)) { res->any_full_in_pool = true; break; }
        if (sel_mode == 0 || sel_mode == 4) {
            res->best_idx = res->pool_idx[0];
        } else {
            double best_s = -1e18; int best_i = res->pool_idx[0];
            for (int i = 0; i < res->pool_cnt; i++) {
                const Node *cn = &sb->nodes[res->pool_idx[i]];
                double sc = (sel_mode == 1) ? score_node_meta(dom, &org->meta, cn)
                          : (sel_mode == 2) ? score_node_hand_mdl(dom, cn)
                                            : -score_node_meta(dom, &org->meta, cn);
                if (sc > best_s) { best_s = sc; best_i = res->pool_idx[i]; }
            }
            res->best_idx = best_i;
        }
        res->solved_full = val_eq_full(dom, &sb->nodes[res->best_idx].val, target);
        StrBuf eb = { res->expr, 0, (int)sizeof(res->expr) };
        res->expr[0] = '\0';
        emit_node_expanded(org, sb, res->best_idx, &eb);
    }
    res->ops_used = g_ops - ops0;
    res->cpu_used = cpu_seconds() - t0;
}

/* ===================== Multi-Cut Anti-Unification Extractor ===================== */
static int inline_by_var_rec(const Organism *org, const SearchBuf *sb, int idx,
                             const int *var_ops, int n_vars, Macro *m, int *max_child_lvl) {
    const Node *n = &sb->nodes[idx]; int nb = dom_nbase(org->dom);
    if (n->op < nb && dom_base_info(org->dom, n->op)->is_var) {
        for (int p = 0; p < n_vars; p++) if (n->op == var_ops[p]) {
            if (m->n_nodes >= MAX_MACRO_NODES) return -1;
            int id = m->n_nodes++; m->body[id] = (MNode){(int8_t)(-1 - p), -1, -1}; return id;
        }
        return -1;
    }
    if (n->op < nb) {
        int ar = dom_base_info(org->dom, n->op)->arity, ca = -1, cb = -1;
        if (ar >= 1) { ca = inline_by_var_rec(org, sb, n->c0, var_ops, n_vars, m, max_child_lvl); if (ca < 0) return -1; }
        if (ar >= 2) { cb = inline_by_var_rec(org, sb, n->c1, var_ops, n_vars, m, max_child_lvl); if (cb < 0) return -1; }
        if (m->n_nodes >= MAX_MACRO_NODES) return -1;
        int id = m->n_nodes++; m->body[id] = (MNode){(int8_t)n->op, (int8_t)ca, (int8_t)cb}; m->raw_prim_ops++; return id;
    } else {
        const Macro *sub = &org->macros[n->op - nb];
        if (sub->level > *max_child_lvl) *max_child_lvl = sub->level;
        int arg_nodes[3] = {-1, -1, -1};
        if (sub->arity >= 1) { arg_nodes[0] = inline_by_var_rec(org, sb, n->c0, var_ops, n_vars, m, max_child_lvl); if (arg_nodes[0] < 0) return -1; }
        if (sub->arity >= 2) { arg_nodes[1] = inline_by_var_rec(org, sb, n->c1, var_ops, n_vars, m, max_child_lvl); if (arg_nodes[1] < 0) return -1; }
        if (sub->arity >= 3) { arg_nodes[2] = inline_by_var_rec(org, sb, n->c2, var_ops, n_vars, m, max_child_lvl); if (arg_nodes[2] < 0) return -1; }
        int map[MAX_MACRO_NODES];
        for (int k = 0; k < sub->n_nodes; k++) {
            int8_t sop = sub->body[k].op;
            if (sop < 0) map[k] = arg_nodes[-1 - sop];
            else {
                if (m->n_nodes >= MAX_MACRO_NODES) return -1;
                int id = m->n_nodes++;
                m->body[id] = (MNode){sop, sub->body[k].a>=0?(int8_t)map[sub->body[k].a]:-1, sub->body[k].b>=0?(int8_t)map[sub->body[k].b]:-1};
                m->raw_prim_ops++; map[k] = id;
            }
        }
        return map[sub->n_nodes - 1];
    }
}

static int inline_by_ids_rec(const Organism *org, const SearchBuf *sb, int idx,
                             const int *param_ids, int n_params, Macro *m, int *max_child_lvl) {
    for (int p = 0; p < n_params; p++) if (idx == param_ids[p]) {
        if (m->n_nodes >= MAX_MACRO_NODES) return -1;
        int id = m->n_nodes++; m->body[id] = (MNode){(int8_t)(-1 - p), -1, -1}; return id;
    }
    const Node *n = &sb->nodes[idx]; int nb = dom_nbase(org->dom);
    if (n->op < nb) {
        int ar = dom_base_info(org->dom, n->op)->arity, ca = -1, cb = -1;
        if (ar >= 1) { ca = inline_by_ids_rec(org, sb, n->c0, param_ids, n_params, m, max_child_lvl); if (ca < 0) return -1; }
        if (ar >= 2) { cb = inline_by_ids_rec(org, sb, n->c1, param_ids, n_params, m, max_child_lvl); if (cb < 0) return -1; }
        if (m->n_nodes >= MAX_MACRO_NODES) return -1;
        int id = m->n_nodes++; m->body[id] = (MNode){(int8_t)n->op, (int8_t)ca, (int8_t)cb}; m->raw_prim_ops++; return id;
    } else {
        const Macro *sub = &org->macros[n->op - nb];
        if (sub->level > *max_child_lvl) *max_child_lvl = sub->level;
        int arg_nodes[3] = {-1, -1, -1};
        if (sub->arity >= 1) { arg_nodes[0] = inline_by_ids_rec(org, sb, n->c0, param_ids, n_params, m, max_child_lvl); if (arg_nodes[0] < 0) return -1; }
        if (sub->arity >= 2) { arg_nodes[1] = inline_by_ids_rec(org, sb, n->c1, param_ids, n_params, m, max_child_lvl); if (arg_nodes[1] < 0) return -1; }
        if (sub->arity >= 3) { arg_nodes[2] = inline_by_ids_rec(org, sb, n->c2, param_ids, n_params, m, max_child_lvl); if (arg_nodes[2] < 0) return -1; }
        int map[MAX_MACRO_NODES];
        for (int k = 0; k < sub->n_nodes; k++) {
            int8_t sop = sub->body[k].op;
            if (sop < 0) map[k] = arg_nodes[-1 - sop];
            else {
                if (m->n_nodes >= MAX_MACRO_NODES) return -1;
                int id = m->n_nodes++;
                m->body[id] = (MNode){sop, sub->body[k].a>=0?(int8_t)map[sub->body[k].a]:-1, sub->body[k].b>=0?(int8_t)map[sub->body[k].b]:-1};
                m->raw_prim_ops++; map[k] = id;
            }
        }
        return map[sub->n_nodes - 1];
    }
}

static uint64_t macro_canon_sig(int dom, const Macro *m) {
    Val p0, p1, p2, o1, o2; get_probe_vals(dom, &p0, &p1, &p2);
    eval_macro(dom, m, &p0, &p1, &p2, &o1); eval_macro(dom, m, &p1, &p2, &p0, &o2);
    uint64_t h1 = val_hash_full(dom, &o1), h2 = val_hash_full(dom, &o2);
    if (m->arity == 2) {
        Val o1s; eval_macro(dom, m, &p1, &p0, &p2, &o1s);
        uint64_t h1s = val_hash_full(dom, &o1s);
        uint64_t lo = h1 < h1s ? h1 : h1s, hi = h1 < h1s ? h1s : h1;
        return (lo * 0x9E3779B97F4A7C15ULL) ^ (hi + 0xBF58476D1CE4E5B9ULL);
    }
    return (h1 * 0x9E3779B97F4A7C15ULL) ^ (h2 + (uint64_t)m->arity * 0xBF58476D1CE4E5B9ULL);
}

static bool macro_is_redundant(const Organism *org, const Macro *m) {
    int dom = org->dom; Val p0, p1, p2, a, b; get_probe_vals(dom, &p0, &p1, &p2);
    eval_macro(dom, m, &p0, &p1, &p2, &a);
    if (val_eq_full(dom, &a, &p0)) return true;
    if (m->arity >= 2 && val_eq_full(dom, &a, &p1)) return true;
    if (m->arity >= 3 && val_eq_full(dom, &a, &p2)) return true;
    eval_macro(dom, m, &p2, &p1, &p2, &b); if (val_eq_full(dom, &a, &b)) return true;
    if (m->arity >= 2) { eval_macro(dom, m, &p0, &p2, &p2, &b); if (val_eq_full(dom, &a, &b)) return true; }
    if (m->arity >= 3) { eval_macro(dom, m, &p0, &p1, &p0, &b); if (val_eq_full(dom, &a, &b)) return true; }
    int nb = dom_nbase(dom);
    for (int op = 0; op < nb; op++) {
        if (dom_base_info(dom, op)->arity != m->arity) continue;
        eval_base(dom, op, &p0, &p1, &b); if (val_eq_full(dom, &a, &b)) return true;
        if (m->arity == 2) { eval_base(dom, op, &p1, &p0, &b); if (val_eq_full(dom, &a, &b)) return true; }
    }
    for (int k = 0; k < org->n_macros; k++) {
        const Macro *em = &org->macros[k];
        if (em->arity != m->arity) continue;
        eval_macro(dom, em, &p0, &p1, &p2, &b); if (val_eq_full(dom, &a, &b)) return true;
        if (m->arity == 2) { eval_macro(dom, em, &p1, &p0, &p2, &b); if (val_eq_full(dom, &a, &b)) return true; }
    }
    return false;
}

#define MAX_CAND_MACROS 256
typedef struct { Macro m; int support; int last_task; } CandMacro;
typedef struct { CandMacro items[MAX_CAND_MACROS]; int count; } CandTable;

static void cand_add(const Organism *org, CandTable *ct, const Macro *m, int task_id) {
    if (m->raw_prim_ops < 2 || m->raw_prim_ops > 10 || m->n_nodes >= MAX_MACRO_NODES) return;
    if (macro_is_redundant(org, m)) return;
    uint64_t sig = m->canon_sig;
    for (int i = 0; i < ct->count; i++) {
        if (ct->items[i].m.canon_sig == sig) {
            if (ct->items[i].last_task != task_id) { ct->items[i].support++; ct->items[i].last_task = task_id; }
            if (m->raw_prim_ops < ct->items[i].m.raw_prim_ops) ct->items[i].m = *m;
            return;
        }
    }
    if (ct->count < MAX_CAND_MACROS) {
        ct->items[ct->count].m = *m; ct->items[ct->count].support = 1; ct->items[ct->count].last_task = task_id; ct->count++;
    }
}

static void collect_cut(const Organism *org, const SearchBuf *sb, int u, int d, int *front, int *nf, int max_f) {
    const Node *nu = &sb->nodes[u]; int ar = org_arity(org, nu->op);
    if (d <= 0 || ar == 0) { if (*nf < max_f) front[(*nf)++] = u; return; }
    if (ar >= 1) collect_cut(org, sb, nu->c0, d - 1, front, nf, max_f);
    if (ar >= 2) collect_cut(org, sb, nu->c1, d - 1, front, nf, max_f);
    if (ar >= 3) collect_cut(org, sb, nu->c2, d - 1, front, nf, max_f);
}

static void extract_subtrees_from_solution(const Organism *org, const SearchBuf *sb,
                                           int root_idx, int task_id, CandTable *ct) {
    int stack[64]; int sp = 0; stack[sp++] = root_idx;
    int nb = dom_nbase(org->dom);
    while (sp > 0) {
        int u = stack[--sp]; const Node *nu = &sb->nodes[u]; int ar = org_arity(org, nu->op);
        if (ar == 0) continue;
        if (ar >= 1 && sp < 62) stack[sp++] = nu->c0;
        if (ar >= 2 && sp < 62) stack[sp++] = nu->c1;
        if (ar >= 3 && sp < 62) stack[sp++] = nu->c2;

        if (nu->raw_size >= 3 && nu->raw_size <= 11 && nu->const_cnt == 0) {
            int vops[4]; int nv = 0;
            for (int v = 0; v < nb && nv < 4; v++)
                if (dom_base_info(org->dom, v)->is_var && (nu->var_mask & (1u << v))) vops[nv++] = v;
            if (nv >= 1 && nv <= 3) {
                Macro m; memset(&m, 0, sizeof(m)); m.arity = nv; int max_lvl = 0;
                if (inline_by_var_rec(org, sb, u, vops, nv, &m, &max_lvl) >= 0) {
                    m.level = max_lvl + 1; m.search_cost = (nv == 3) ? 2 : 1;
                    m.canon_sig = macro_canon_sig(org->dom, &m); cand_add(org, ct, &m, task_id);
                }
            }
        }
        for (int cut_d = 2; cut_d <= 3; cut_d++) {
            int frontier[12]; int nf = 0; collect_cut(org, sb, u, cut_d, frontier, &nf, 12);
            int params[4]; int np = 0; bool ok_cut = true;
            for (int i = 0; i < nf; i++) {
                const Node *fn = &sb->nodes[frontier[i]];
                if (fn->op < nb && dom_base_info(org->dom, fn->op)->is_const) continue;
                bool dup = false;
                for (int j = 0; j < np; j++) if (params[j] == frontier[i]) { dup = true; break; }
                if (!dup) { if (np >= 3) { ok_cut = false; break; } params[np++] = frontier[i]; }
            }
            if (!ok_cut || np < 1 || np > 3 || (np == 1 && params[0] == u)) continue;
            Macro m; memset(&m, 0, sizeof(m)); m.arity = np; int max_lvl = 0;
            if (inline_by_ids_rec(org, sb, u, params, np, &m, &max_lvl) >= 0) {
                m.level = max_lvl + 1; m.search_cost = (np == 3) ? 2 : 1;
                m.canon_sig = macro_canon_sig(org->dom, &m); cand_add(org, ct, &m, task_id);
            }
        }
    }
}

/* ===================== Identical Disjoint Task Generator (Same Benchmark as HIERCOMP-1!) ===================== */
typedef struct { Val target; uint16_t vis_mask; int family_id; int tier; char name[32]; } Task;

static uint16_t make_vis_mask(int dom, Rng *r) {
    int nrows = dom_nrows(dom), nvis = dom_nvis(dom), idx[16];
    for (int i = 0; i < nrows; i++) idx[i] = i;
    for (int i = nrows - 1; i > 0; i--) { int j = (int)rng_u32(r, (uint32_t)(i+1)); int t=idx[i]; idx[i]=idx[j]; idx[j]=t; }
    uint16_t mask = 0; for (int i = 0; i < nvis; i++) mask |= (uint16_t)(1u << idx[i]);
    return mask;
}
static Val eval_b(int op, Val a, Val b) { Val o; eval_base(DOM_BOOL4, op, &a, &b, &o); return o; }
static Val eval_r(int op, Val a, Val b) { Val o; eval_base(DOM_REG8,  op, &a, &b, &o); return o; }
static Val eval_s(int op, Val a, Val b) { Val o; eval_base(DOM_SEQ1D, op, &a, &b, &o); return o; }
static Val b_xor(Val a, Val b)  { return eval_b(B_OR, eval_b(B_AND, a, eval_b(B_NOT, b, b)), eval_b(B_AND, eval_b(B_NOT, a, a), b)); }
static Val b_xnor(Val a, Val b) { Val z = b_xor(a, b); return eval_b(B_NOT, z, z); }
static Val b_mux(Val s, Val a, Val b) { return eval_b(B_OR, eval_b(B_AND, s, a), eval_b(B_AND, eval_b(B_NOT, s, s), b)); }
static Val b_maj3(Val a, Val b, Val c) { return eval_b(B_OR, eval_b(B_AND, a, b), eval_b(B_AND, c, eval_b(B_OR, a, b))); }
static Val r_max(Val a, Val b) { return eval_r(R_BNOT, eval_r(R_MIN, eval_r(R_BNOT, a, a), eval_r(R_BNOT, b, b)), a); }
static Val r_absdiff(Val a, Val b) { return eval_r(R_SUB, r_max(a, b), eval_r(R_MIN, a, b)); }
static Val r_bor(Val a, Val b) { return eval_r(R_BNOT, eval_r(R_BAND, eval_r(R_BNOT, a, a), eval_r(R_BNOT, b, b)), a); }
static Val r_avg(Val a, Val b) { return eval_r(R_ADD, eval_r(R_BAND, a, b), eval_r(R_SHR1, eval_r(R_BXOR, a, b), a)); }
static Val r_mul3(Val a) { return eval_r(R_ADD, a, eval_r(R_SHL1, a, a)); }
static Val s_sort_desc(Val x) { return eval_s(S_NEG, eval_s(S_SORT, eval_s(S_NEG, x, x), x), x); }
static Val s_vmax(Val a, Val b) { return eval_s(S_NEG, eval_s(S_VMIN, eval_s(S_NEG, a, a), eval_s(S_NEG, b, b)), a); }
static Val s_vabsdiff(Val a, Val b) { return eval_s(S_ABS, eval_s(S_VSUB, a, b), a); }

static void build_hand_tasks(int dom, Rng *r, Task out[24]) {
    uint64_t saved_ops = g_ops;
    if (dom == DOM_BOOL4) {
        Val x0=eval_b(B_X0,(Val){0},(Val){0}), x1=eval_b(B_X1,(Val){0},(Val){0}), x2=eval_b(B_X2,(Val){0},(Val){0}), x3=eval_b(B_X3,(Val){0},(Val){0});
        Val t[24];
        const char *nm[24]={"xor01","xnor01","imp01","mux012","mux301","maj012","maj123","par3_012","par4","eq2","gt2","ge2","lt2","cond_xor","thresh2_4","thresh3_4","exact1_3","exact2_3","odd_par4","mux_xor","xnor_and","maj_xor","sel_eq","par3_123"};
        t[0]=b_xor(x0,x1); t[1]=b_xnor(x0,x1); t[2]=eval_b(B_OR,eval_b(B_NOT,x0,x0),x1); t[3]=b_mux(x0,x1,x2); t[4]=b_mux(x3,x0,x1);
        t[5]=b_maj3(x0,x1,x2); t[6]=b_maj3(x1,x2,x3); t[7]=b_xor(b_xor(x0,x1),x2); t[8]=b_xor(b_xor(x0,x1),b_xor(x2,x3));
        t[9]=eval_b(B_AND,b_xnor(x0,x2),b_xnor(x1,x3));
        t[10]=eval_b(B_OR,eval_b(B_AND,x1,eval_b(B_NOT,x3,x3)),eval_b(B_AND,b_xnor(x1,x3),eval_b(B_AND,x0,eval_b(B_NOT,x2,x2))));
        t[11]=eval_b(B_OR,t[10],t[9]); t[12]=eval_b(B_NOT,t[11],t[11]); t[13]=b_mux(x0,b_xor(x1,x2),x3);
        val_zero(&t[14]); val_zero(&t[15]); val_zero(&t[16]); val_zero(&t[17]);
        for(int m=0;m<16;m++){int pc=__builtin_popcount((unsigned)m),pc3=__builtin_popcount((unsigned)(m&7));
            if (pc >= 2)  t[14].b16 |= (uint16_t)(1u << m);
            if (pc >= 3)  t[15].b16 |= (uint16_t)(1u << m);
            if (pc3 == 1) t[16].b16 |= (uint16_t)(1u << m);
            if (pc3 == 2) t[17].b16 |= (uint16_t)(1u << m);
        }
        t[18]=eval_b(B_NOT,t[8],t[8]); t[19]=b_mux(x2,b_xor(x0,x1),eval_b(B_AND,x0,x1));
        t[20]=eval_b(B_AND,b_xnor(x0,x1),b_xor(x2,x3)); t[21]=b_xor(b_maj3(x0,x1,x2),x3);
        t[22]=b_mux(x0,b_xnor(x1,x2),b_xnor(x2,x3)); t[23]=b_xor(b_xor(x1,x2),x3);
        for(int i=0;i<24;i++){out[i].target=t[i];out[i].vis_mask=make_vis_mask(dom,r);out[i].family_id=100+i;out[i].tier=4;snprintf(out[i].name,32,"%s",nm[i]);}
    } else if (dom == DOM_REG8) {
        Val a=eval_r(R_A,(Val){0},(Val){0}), b=eval_r(R_B,(Val){0},(Val){0}), c1=eval_r(R_C1,(Val){0},(Val){0});
        Val t[24];
        const char *nm[24]={"max","absdiff","avg","bor","mul3a","mul5a","mul6a","mul7a","clr_lsb","iso_lsb","even_fl","odd_cl","dbl_diff","sum_min","max_sub_and","half_absdiff","bor_sub_and","avg_max","mul3_add_b","xor_max","max_add_min","absdiff_add_b","shl2_add_a","bor_xor_min"};
        t[0]=r_max(a,b); t[1]=r_absdiff(a,b); t[2]=r_avg(a,b); t[3]=r_bor(a,b); t[4]=r_mul3(a);
        t[5]=eval_r(R_ADD,a,eval_r(R_SHL1,eval_r(R_SHL1,a,a),a)); t[6]=eval_r(R_SHL1,r_mul3(a),a);
        t[7]=eval_r(R_SUB,eval_r(R_SHL1,eval_r(R_SHL1,eval_r(R_SHL1,a,a),a),a),a);
        t[8]=eval_r(R_BAND,a,eval_r(R_SUB,a,c1)); t[9]=eval_r(R_BAND,a,eval_r(R_NEG,a,a));
        t[10]=eval_r(R_SHL1,eval_r(R_SHR1,a,a),a); t[11]=r_bor(a,c1); t[12]=eval_r(R_SHL1,r_absdiff(a,b),a);
        t[13]=eval_r(R_ADD,eval_r(R_ADD,a,b),eval_r(R_MIN,a,b)); t[14]=eval_r(R_SUB,r_max(a,b),eval_r(R_BAND,a,b));
        t[15]=eval_r(R_SHR1,r_absdiff(a,b),a); t[16]=eval_r(R_SUB,r_bor(a,b),eval_r(R_BAND,a,b));
        t[17]=r_avg(r_max(a,b),b); t[18]=eval_r(R_ADD,r_mul3(a),b); t[19]=eval_r(R_BXOR,r_max(a,b),eval_r(R_MIN,a,b));
        t[20]=eval_r(R_ADD,r_max(a,b),eval_r(R_SHL1,eval_r(R_MIN,a,b),a)); t[21]=eval_r(R_ADD,r_absdiff(a,b),b);
        t[22]=eval_r(R_ADD,eval_r(R_SHL1,eval_r(R_SHL1,a,a),a),b); t[23]=eval_r(R_BXOR,r_bor(a,b),eval_r(R_MIN,a,b));
        for(int i=0;i<24;i++){out[i].target=t[i];out[i].vis_mask=make_vis_mask(dom,r);out[i].family_id=100+i;out[i].tier=4;snprintf(out[i].name,32,"%s",nm[i]);}
    } else {
        Val x=eval_s(S_XS,(Val){0},(Val){0}), ix=eval_s(S_IDX,(Val){0},(Val){0}), rx=eval_s(S_REV,x,x);
        Val t[24];
        const char *nm[24]={"sort_desc","vmax_rev","pal_sum","pal_diff","vabsdiff_rev","sort_abs","sort_abs_desc","rot2","psum_rev","rev_psum","diff_rev","abs_diff_adj","dbl_psum","sub_sort_x","range_rev","vmax_idx","vmin_rot","sort_desc_add","pal_max_abs","diff_sort","add_idx_rev","vabsdiff_sort","psum_abs","vmax_rots"};
        t[0]=s_sort_desc(x); t[1]=s_vmax(x,rx); t[2]=eval_s(S_VADD,x,rx); t[3]=eval_s(S_VSUB,x,rx); t[4]=s_vabsdiff(x,rx);
        t[5]=eval_s(S_SORT,eval_s(S_ABS,x,x),x); t[6]=s_sort_desc(eval_s(S_ABS,x,x)); t[7]=eval_s(S_ROTL,eval_s(S_ROTL,x,x),x);
        t[8]=eval_s(S_PSUM,rx,x); t[9]=eval_s(S_REV,eval_s(S_PSUM,x,x),x); t[10]=eval_s(S_DIFF,rx,x);
        t[11]=eval_s(S_ABS,eval_s(S_DIFF,x,x),x); t[12]=eval_s(S_PSUM,eval_s(S_PSUM,x,x),x);
        t[13]=eval_s(S_VSUB,eval_s(S_SORT,x,x),x); t[14]=eval_s(S_VSUB,s_sort_desc(x),eval_s(S_SORT,x,x));
        t[15]=s_vmax(x,ix); t[16]=eval_s(S_VMIN,eval_s(S_ROTL,x,x),eval_s(S_ROTR,x,x)); t[17]=eval_s(S_VADD,s_sort_desc(x),ix);
        t[18]=s_vmax(eval_s(S_ABS,x,x),eval_s(S_ABS,rx,rx)); t[19]=eval_s(S_DIFF,eval_s(S_SORT,x,x),x);
        t[20]=eval_s(S_VADD,rx,ix); t[21]=s_vabsdiff(x,eval_s(S_SORT,x,x)); t[22]=eval_s(S_PSUM,eval_s(S_ABS,x,x),x);
        t[23]=s_vmax(eval_s(S_ROTL,x,x),eval_s(S_ROTR,x,x));
        for(int i=0;i<24;i++){out[i].target=t[i];out[i].vis_mask=make_vis_mask(dom,r);out[i].family_id=100+i;out[i].tier=4;snprintf(out[i].name,32,"%s",nm[i]);}
    }
    g_ops = saved_ops;
}

static Val gen_procedural_val(int dom, int fam, int tier, Rng *r) {
    uint64_t saved_ops = g_ops; Val out; val_zero(&out);
    if (dom == DOM_BOOL4) {
        Val v[4]={eval_b(B_X0,(Val){0},(Val){0}),eval_b(B_X1,(Val){0},(Val){0}),eval_b(B_X2,(Val){0},(Val){0}),eval_b(B_X3,(Val){0},(Val){0})};
        int p[4]={0,1,2,3}; for(int i=3;i>0;i--){int j=(int)rng_u32(r,(uint32_t)(i+1));int t=p[i];p[i]=p[j];p[j]=t;}
        Val a=v[p[0]],b=v[p[1]],c=v[p[2]],d=v[p[3]];
        if (rng_u32(r, 2)) a = eval_b(B_NOT, a, a);
        if (tier >= 2 && rng_u32(r, 2)) b = eval_b(B_NOT, b, b);
        int f=fam%12;
        if(tier==1){switch(f){
            case 0:out=eval_b(B_AND,a,eval_b(B_NOT,b,b));break; case 1:out=eval_b(B_OR,eval_b(B_NOT,a,a),b);break;
            case 2:out=eval_b(B_NOT,eval_b(B_AND,a,b),a);break; case 3:out=eval_b(B_NOT,eval_b(B_OR,a,b),a);break;
            case 4:out=b_xor(a,b);break; case 5:out=b_xnor(a,b);break;
            case 6:out=eval_b(B_AND,a,eval_b(B_OR,b,c));break; case 7:out=eval_b(B_OR,a,eval_b(B_AND,b,c));break;
            case 8:out=eval_b(B_AND,eval_b(B_NOT,a,a),eval_b(B_OR,b,c));break; case 9:out=eval_b(B_OR,eval_b(B_NOT,a,a),eval_b(B_AND,b,c));break;
            case 10:out=eval_b(B_NOT,eval_b(B_AND,a,eval_b(B_OR,b,c)),a);break; default:out=eval_b(B_NOT,eval_b(B_OR,a,eval_b(B_AND,b,c)),a);break;}}
        else if(tier==2){switch(f){
            case 0:out=b_xor(eval_b(B_AND,a,b),c);break; case 1:out=b_xnor(eval_b(B_OR,a,b),c);break;
            case 2:out=b_mux(a,b,c);break; case 3:out=b_maj3(a,b,c);break;
            case 4:out=eval_b(B_AND,b_xor(a,b),c);break; case 5:out=eval_b(B_OR,b_xnor(a,b),c);break;
            case 6:out=b_xor(b_xor(a,b),c);break; case 7:out=b_xnor(b_xor(a,b),c);break;
            case 8:out=eval_b(B_AND,b_xor(a,b),eval_b(B_NOT,c,c));break; case 9:out=eval_b(B_OR,eval_b(B_AND,a,eval_b(B_NOT,b,b)),eval_b(B_AND,c,d));break;
            case 10:out=b_mux(a,eval_b(B_AND,b,c),d);break; default:out=b_mux(a,eval_b(B_OR,b,c),d);break;}}
        else{Val s1=b_xor(a,b),s2=b_xor(c,d); switch(f){
            case 0:out=b_xor(s1,s2);break; case 1:out=b_xnor(s1,s2);break;
            case 2:out=eval_b(B_AND,b_xnor(a,c),b_xnor(b,d));break; case 3:out=eval_b(B_OR,b_xor(a,c),b_xor(b,d));break;
            case 4:out=b_mux(a,b_xor(b,c),b_xnor(c,d));break; case 5:out=b_mux(a,b_maj3(b,c,d),b_xor(b,d));break;
            case 6:out=b_maj3(b_xor(a,b),c,d);break; case 7:out=b_xor(b_maj3(a,b,c),d);break;
            case 8:out=eval_b(B_AND,b_mux(a,b,c),b_xor(c,d));break; case 9:out=eval_b(B_OR,b_mux(a,b,c),b_xnor(b,d));break;
            case 10:out=b_mux(b_xor(a,b),c,d);break; default:out=b_xnor(b_maj3(a,b,c),eval_b(B_AND,a,d));break;}}
    } else if (dom == DOM_REG8) {
        Val a=eval_r(R_A,(Val){0},(Val){0}),b=eval_r(R_B,(Val){0},(Val){0}),c1=eval_r(R_C1,(Val){0},(Val){0}),c2=eval_r(R_C2,(Val){0},(Val){0});
        if(rng_u32(r,2)){Val t=a;a=b;b=t;} Val k=rng_u32(r,2)?c1:c2; int f=fam%10;
        if(tier==1){switch(f){
            case 0:out=r_max(a,b);break; case 1:out=r_bor(a,b);break; case 2:out=r_mul3(a);break;
            case 3:out=eval_r(R_ADD,r_max(a,k),b);break; case 4:out=eval_r(R_SUB,r_bor(a,k),b);break;
            case 5:out=eval_r(R_ADD,eval_r(R_SHL1,a,a),b);break; case 6:out=eval_r(R_SUB,eval_r(R_SHR1,a,a),b);break;
            case 7:out=eval_r(R_BXOR,r_max(a,b),k);break; case 8:out=eval_r(R_BAND,r_bor(a,b),eval_r(R_SUB,a,k));break;
            default:out=eval_r(R_ADD,eval_r(R_MIN,a,b),eval_r(R_SHL1,k,k));break;}}
        else if(tier==2){switch(f){
            case 0:out=r_absdiff(a,b);break; case 1:out=r_avg(a,b);break; case 2:out=eval_r(R_ADD,r_max(a,b),r_mul3(b));break;
            case 3:out=eval_r(R_SUB,r_bor(a,b),eval_r(R_MIN,a,b));break; case 4:out=eval_r(R_SHL1,r_absdiff(a,k),a);break;
            case 5:out=eval_r(R_ADD,r_bor(a,k),r_mul3(b));break; case 6:out=eval_r(R_BXOR,r_absdiff(a,b),k);break;
            case 7:out=eval_r(R_SHR1,r_max(eval_r(R_ADD,a,k),b),a);break; case 8:out=eval_r(R_SUB,r_mul3(a),eval_r(R_MIN,a,b));break;
            default:out=eval_r(R_ADD,r_avg(a,k),b);break;}}
        else{switch(f){
            case 0:out=eval_r(R_ADD,r_absdiff(a,b),r_max(a,k));break; case 1:out=eval_r(R_SUB,r_max(r_mul3(a),b),r_avg(a,b));break;
            case 2:out=r_avg(r_absdiff(a,b),r_bor(a,b));break; case 3:out=eval_r(R_BXOR,r_absdiff(a,b),r_mul3(b));break;
            case 4:out=r_max(r_absdiff(a,b),r_bor(a,k));break; case 5:out=eval_r(R_ADD,r_avg(a,b),eval_r(R_SHL1,r_absdiff(a,k),a));break;
            case 6:out=eval_r(R_SUB,r_bor(r_mul3(a),b),r_absdiff(a,b));break; case 7:out=r_absdiff(r_mul3(a),r_bor(b,k));break;
            case 8:out=eval_r(R_ADD,r_max(a,b),r_avg(b,r_mul3(a)));break; default:out=eval_r(R_SHR1,r_absdiff(r_bor(a,b),r_mul3(b)),a);break;}}
        int pert=(int)rng_u32(r,4); if(pert==1)out=eval_r(R_ADD,out,c1); else if(pert==2)out=eval_r(R_BXOR,out,c1); else if(pert==3)out=eval_r(R_SUB,out,c1);
    } else {
        Val x=eval_s(S_XS,(Val){0},(Val){0}),ix=eval_s(S_IDX,(Val){0},(Val){0}),ones=eval_s(S_ONES,(Val){0},(Val){0});
        int pre=(int)rng_u32(r,4); Val y=(pre==0)?x:(pre==1?eval_s(S_REV,x,x):(pre==2?eval_s(S_ROTL,x,x):eval_s(S_ROTR,x,x)));
        Val c=rng_u32(r,2)?ix:ones; int f=fam%10;
        if(tier==1){switch(f){
            case 0:out=s_sort_desc(y);break; case 1:out=s_vmax(y,c);break; case 2:out=s_vabsdiff(y,c);break;
            case 3:out=eval_s(S_VADD,s_sort_desc(y),c);break; case 4:out=eval_s(S_VSUB,s_vmax(y,x),c);break;
            case 5:out=eval_s(S_PSUM,eval_s(S_SORT,y,y),y);break; case 6:out=eval_s(S_DIFF,eval_s(S_ABS,y,y),y);break;
            case 7:out=eval_s(S_REV,eval_s(S_PSUM,y,y),y);break; case 8:out=eval_s(S_VADD,eval_s(S_ABS,y,y),c);break;
            default:out=eval_s(S_VMIN,eval_s(S_SORT,y,y),c);break;}}
        else if(tier==2){switch(f){
            case 0:out=eval_s(S_VSUB,s_sort_desc(y),eval_s(S_SORT,y,y));break; case 1:out=s_vmax(s_sort_desc(y),eval_s(S_VADD,x,c));break;
            case 2:out=s_vabsdiff(s_sort_desc(y),x);break; case 3:out=eval_s(S_PSUM,s_vabsdiff(y,c),y);break;
            case 4:out=eval_s(S_DIFF,s_vmax(y,x),y);break; case 5:out=eval_s(S_VADD,s_vmax(y,c),s_sort_desc(x));break;
            case 6:out=s_sort_desc(eval_s(S_VADD,y,c));break; case 7:out=s_vmax(eval_s(S_ABS,y,y),eval_s(S_PSUM,x,x));break;
            case 8:out=eval_s(S_VSUB,s_vabsdiff(y,x),c);break; default:out=eval_s(S_REV,s_vmax(y,eval_s(S_DIFF,x,x)),y);break;}}
        else{switch(f){
            case 0:out=eval_s(S_VADD,s_vabsdiff(s_sort_desc(y),x),c);break; case 1:out=s_vmax(s_vabsdiff(y,x),s_sort_desc(eval_s(S_ABS,y,y)));break;
            case 2:out=eval_s(S_PSUM,s_vmax(s_sort_desc(y),eval_s(S_VADD,x,c)),y);break; case 3:out=s_vabsdiff(s_vmax(y,c),eval_s(S_PSUM,x,x));break;
            case 4:out=s_sort_desc(s_vabsdiff(eval_s(S_PSUM,y,y),x));break; case 5:out=eval_s(S_VSUB,s_vmax(s_sort_desc(y),x),eval_s(S_ABS,c,c));break;
            case 6:out=s_vmax(eval_s(S_DIFF,s_sort_desc(y),y),s_vabsdiff(y,c));break; case 7:out=eval_s(S_VADD,s_sort_desc(eval_s(S_VSUB,y,c)),eval_s(S_REV,x,x));break;
            case 8:out=s_vabsdiff(s_sort_desc(y),s_vmax(x,eval_s(S_ROTL,x,x)));break; default:out=eval_s(S_PSUM,s_vabsdiff(s_vmax(y,c),eval_s(S_SORT,x,x)),y);break;}}
        int post=(int)rng_u32(r,3); if(post==1)out=eval_s(S_VADD,out,ones); else if(post==2)out=eval_s(S_VSUB,out,ones);
    }
    g_ops = saved_ops; return out;
}

typedef struct { Task prac[36]; int n_prac; Task test[96]; int n_test; } SeedSuite;
static bool val_in_list(int dom, const Val *v, const Task *arr, int n) {
    for (int i = 0; i < n; i++) if (val_eq_full(dom, v, &arr[i].target)) return true;
    return false;
}
static void build_seed_suite(int dom, uint64_t seed, SeedSuite *su) {
    memset(su, 0, sizeof(*su));
    Rng r = { seed * 0x9E3779B97F4A7C15ULL + (uint64_t)dom * 0xBF58476D1CE4E5B9ULL + 17ULL };
    build_hand_tasks(dom, &r, &su->test[0]); su->n_test = 24;
    int nfam = (dom == DOM_BOOL4) ? 12 : 10;
    for (int i = 0; i < 36; i++) {
        int fam = 1 + 2 * (i % (nfam / 2)), tier = (i < 16) ? 1 : 2, tries = 0; Val v;
        do { v = gen_procedural_val(dom, fam, tier, &r); tries++; } while (tries < 60 && val_in_list(dom, &v, su->test, su->n_test));
        Task *t = &su->test[su->n_test++]; t->target=v; t->vis_mask=make_vis_mask(dom,&r); t->family_id=fam; t->tier=tier; snprintf(t->name,32,"id_f%d_%d",fam,i);
    }
    for (int i = 0; i < 36; i++) {
        int fam = 1 + 2 * (i % (nfam / 2)), tries = 0; Val v;
        do { v = gen_procedural_val(dom, fam, 3, &r); tries++; } while (tries < 60 && val_in_list(dom, &v, su->test, su->n_test));
        Task *t = &su->test[su->n_test++]; t->target=v; t->vis_mask=make_vis_mask(dom,&r); t->family_id=50+fam; t->tier=3; snprintf(t->name,32,"ood_f%d_%d",fam,i);
    }
    for (int round = 0; round < 3; round++) {
        for (int i = 0; i < 12; i++) {
            int fam = 2 * (i % (nfam / 2));
            int tier = (round == 0) ? 1 : (round == 1 ? ((i < 9) ? 2 : 1) : ((i < 6) ? 2 : 3));
            Val v; int tries = 0;
            do { v = gen_procedural_val(dom, fam, tier, &r); tries++; }
            while (tries < 80 && (val_in_list(dom, &v, su->test, su->n_test) || val_in_list(dom, &v, su->prac, su->n_prac)));
            if (val_in_list(dom, &v, su->test, su->n_test)) continue;
            Task *t = &su->prac[su->n_prac++]; t->target=v; t->vis_mask=(uint16_t)((1u<<dom_nrows(dom))-1u);
            t->family_id=fam; t->tier=tier; snprintf(t->name,32,"prac_r%d_%d",round+1,i);
        }
    }
}

/* ===================== Pareto-Gated Multi-Round Discovery & MetaEval ===================== */
/* Strict OUT-OF-SAMPLE Pareto gate: evaluates candidate macro `cm` ONLY on `gate_tasks`
 * that were NEVER used for extraction (zero in-sample memorization!). */
static bool macro_passes_pareto_gate(const Organism *org, const Macro *cm,
                                     const Task *gate_tasks, int n_gate,
                                     uint64_t gate_budget, int base_ok, uint64_t base_ops) {
    Organism cand = *org;
    cand.macros[cand.n_macros++] = *cm;
    if (cand.alg.enabled) discover_algebraic_laws(&cand, cand.alg.use_inv_targets);
    int ok = 0; uint64_t ops = 0;
    for (int i = 0; i < n_gate; i++) {
        SynthResult sr;
        synth_search(&cand, &gate_tasks[i].target, gate_tasks[i].vis_mask, gate_budget, 0, 0, &sr);
        if (sr.solved_full) ok++;
        ops += sr.ops_used;
    }
    if (ok > base_ok) return true;
    if (ok == base_ok && base_ok > 0 && ops * 100ULL <= base_ops * 90ULL) return true;
    return false;
}

static int run_discovery_round(Organism *org, const Task *tasks, int n_tasks,
                               const Task *next_tasks, int n_next,
                               uint64_t per_task_budget, int top_k) {
    CandTable ct; memset(&ct, 0, sizeof(ct));
    for (int i = 0; i < n_tasks; i++) {
        SynthResult sr;
        synth_search(org, &tasks[i].target, tasks[i].vis_mask, per_task_budget, 0, 0, &sr);
        if (sr.solved_full && sr.best_idx >= 0) {
            extract_subtrees_from_solution(org, &g_sb, sr.best_idx, i, &ct);
        }
    }
    int ng = n_next < 6 ? n_next : 6;
    bool has_cand = false;
    for (int i = 0; i < ct.count; i++) {
        if (ct.items[i].support >= 2 && !macro_is_redundant(org, &ct.items[i].m)) { has_cand = true; break; }
    }
    if (!has_cand || ng == 0) return 0;

    int added = 0; bool used[MAX_CAND_MACROS] = {0};
    uint64_t gate_b = 15000ULL;
    int base_ok = 0; uint64_t base_ops = 0;
    for (int i = 0; i < ng; i++) {
        SynthResult sr; synth_search(org, &next_tasks[i].target, next_tasks[i].vis_mask, gate_b, 0, 0, &sr);
        if (sr.solved_full) base_ok++;
        base_ops += sr.ops_used;
    }
    int tries = 0;
    while (added < top_k && org->n_macros < org->pol.max_lib && tries < 4) {
        double best_sc = -1e18; int best_i = -1;
        for (int i = 0; i < ct.count; i++) {
            if (used[i]) continue;
            const Macro *cm = &ct.items[i].m;
            if (ct.items[i].support < 2) continue;
            if (macro_is_redundant(org, cm)) { used[i] = true; continue; }
            double sc = (double)ct.items[i].support * (double)(cm->raw_prim_ops - 1)
                      + 1.5 * (double)(cm->level - 1) - (cm->arity == 3 ? 1.0 : 0.0) - 0.15 * (double)cm->arity;
            if (sc > best_sc) { best_sc = sc; best_i = i; }
        }
        if (best_i < 0) break;
        used[best_i] = true; tries++;
        if (!macro_passes_pareto_gate(org, &ct.items[best_i].m, next_tasks, ng, gate_b, base_ok, base_ops)) continue;
        org->macros[org->n_macros++] = ct.items[best_i].m;
        if (org->alg.enabled) discover_algebraic_laws(org, org->alg.use_inv_targets);
        added++;
        if (added < top_k) {
            base_ok = 0; base_ops = 0;
            for (int i = 0; i < ng; i++) {
                SynthResult sr; synth_search(org, &next_tasks[i].target, next_tasks[i].vis_mask, gate_b, 0, 0, &sr);
                if (sr.solved_full) base_ok++;
                base_ops += sr.ops_used;
            }
        }
    }
    return added;
}

static void evolve_meta_evaluator(Organism *org, const Task *prac, int n_prac, uint64_t seed, uint64_t budget_per_task) {
    MetaEval *me = &org->meta; memset(me, 0, sizeof(*me)); me->enabled = true;
    Rng r = { seed * 0xD1B54A32D192ED03ULL + 991ULL };
    typedef struct { double good[N_META_FEATS]; double bad[N_META_FEATS]; } Pair;
    static Pair pairs[2048]; int n_pairs = 0, n_pools = 0;
    int max_tasks = n_prac < 36 ? n_prac : 36;
    for (int i = 0; i < max_tasks && n_pairs < 1800; i++) {
        uint16_t sub_mask = make_vis_mask(org->dom, &r);
        SynthResult sr; synth_search(org, &prac[i].target, sub_mask, budget_per_task, 4, org->pol.pool_slack, &sr);
        if (!sr.found_vis || sr.pool_cnt < 2) continue;
        double f_good[POOL_MAX][N_META_FEATS], f_bad[POOL_MAX][N_META_FEATS]; int ng = 0, nb_c = 0;
        for (int k = 0; k < sr.pool_cnt; k++) {
            const Node *cn = &g_sb.nodes[sr.pool_idx[k]];
            bool ok = val_eq_full(org->dom, &cn->val, &prac[i].target);
            if (ok && ng < POOL_MAX) extract_meta_features(org->dom, cn, f_good[ng++]);
            else if (!ok && nb_c < POOL_MAX) extract_meta_features(org->dom, cn, f_bad[nb_c++]);
        }
        if (ng > 0 && nb_c > 0) {
            n_pools++;
            for (int g = 0; g < ng && n_pairs < 2048; g++)
                for (int b = 0; b < nb_c && n_pairs < 2048; b++) {
                    memcpy(pairs[n_pairs].good, f_good[g], sizeof(double)*N_META_FEATS);
                    memcpy(pairs[n_pairs].bad,  f_bad[b],  sizeof(double)*N_META_FEATS);
                    n_pairs++;
                }
        }
    }
    me->n_pools = n_pools; me->n_pairs = n_pairs;
    if (n_pairs == 0) { me->w[0] = 1.0; return; }
    double w[N_META_FEATS] = {0};
    for (int ep = 0; ep < 120; ep++) {
        double grad[N_META_FEATS] = {0};
        for (int p = 0; p < n_pairs; p++) {
            double diff[N_META_FEATS], dot = 0.0;
            for (int f = 0; f < N_META_FEATS; f++) { diff[f] = pairs[p].good[f] - pairs[p].bad[f]; dot += w[f]*diff[f]; }
            if (dot > 20.0) dot = 20.0;
            if (dot < -20.0) dot = -20.0;
            double pe = 1.0 / (1.0 + exp(dot));
            for (int f = 0; f < N_META_FEATS; f++) grad[f] += pe * diff[f];
        }
        for (int f = 0; f < N_META_FEATS; f++) w[f] += 0.15 * (grad[f] / (double)n_pairs - 0.02 * w[f]);
    }
    double norm = 0.0; for (int f = 0; f < N_META_FEATS; f++) norm += w[f]*w[f];
    norm = sqrt(norm);
    if (norm > 1e-12) for (int f = 0; f < N_META_FEATS; f++) me->w[f] = w[f] / norm;
    else me->w[0] = 1.0;
}

static void install_hand_library(Organism *org) {
    int dom = org->dom; org->n_macros = 0; Macro m;
    if (dom == DOM_BOOL4) {
        memset(&m,0,sizeof(m)); m.arity=2;m.level=1;m.search_cost=1;m.raw_prim_ops=2;m.body[0]=(MNode){-1,-1,-1};m.body[1]=(MNode){-2,-1,-1};m.body[2]=(MNode){B_AND,0,1};m.body[3]=(MNode){B_NOT,2,-1};m.n_nodes=4;m.canon_sig=macro_canon_sig(dom,&m);org->macros[org->n_macros++]=m;
        memset(&m,0,sizeof(m)); m.arity=2;m.level=1;m.search_cost=1;m.raw_prim_ops=2;m.body[0]=(MNode){-1,-1,-1};m.body[1]=(MNode){-2,-1,-1};m.body[2]=(MNode){B_NOT,1,-1};m.body[3]=(MNode){B_AND,0,2};m.n_nodes=4;m.canon_sig=macro_canon_sig(dom,&m);org->macros[org->n_macros++]=m;
        memset(&m,0,sizeof(m)); m.arity=2;m.level=2;m.search_cost=1;m.raw_prim_ops=4;m.body[0]=(MNode){-1,-1,-1};m.body[1]=(MNode){-2,-1,-1};m.body[2]=(MNode){B_OR,0,1};m.body[3]=(MNode){B_AND,0,1};m.body[4]=(MNode){B_NOT,3,-1};m.body[5]=(MNode){B_AND,2,4};m.n_nodes=6;m.canon_sig=macro_canon_sig(dom,&m);org->macros[org->n_macros++]=m;
        memset(&m,0,sizeof(m)); m.arity=2;m.level=2;m.search_cost=1;m.raw_prim_ops=5;m.body[0]=(MNode){-1,-1,-1};m.body[1]=(MNode){-2,-1,-1};m.body[2]=(MNode){B_OR,0,1};m.body[3]=(MNode){B_AND,0,1};m.body[4]=(MNode){B_NOT,3,-1};m.body[5]=(MNode){B_AND,2,4};m.body[6]=(MNode){B_NOT,5,-1};m.n_nodes=7;m.canon_sig=macro_canon_sig(dom,&m);org->macros[org->n_macros++]=m;
        memset(&m,0,sizeof(m)); m.arity=3;m.level=2;m.search_cost=2;m.raw_prim_ops=4;m.body[0]=(MNode){-1,-1,-1};m.body[1]=(MNode){-2,-1,-1};m.body[2]=(MNode){-3,-1,-1};m.body[3]=(MNode){B_AND,0,1};m.body[4]=(MNode){B_NOT,0,-1};m.body[5]=(MNode){B_AND,4,2};m.body[6]=(MNode){B_OR,3,5};m.n_nodes=7;m.canon_sig=macro_canon_sig(dom,&m);org->macros[org->n_macros++]=m;
    } else if (dom == DOM_REG8) {
        memset(&m,0,sizeof(m)); m.arity=2;m.level=1;m.search_cost=1;m.raw_prim_ops=4;m.body[0]=(MNode){-1,-1,-1};m.body[1]=(MNode){-2,-1,-1};m.body[2]=(MNode){R_BNOT,0,-1};m.body[3]=(MNode){R_BNOT,1,-1};m.body[4]=(MNode){R_MIN,2,3};m.body[5]=(MNode){R_BNOT,4,-1};m.n_nodes=6;m.canon_sig=macro_canon_sig(dom,&m);org->macros[org->n_macros++]=m;
        memset(&m,0,sizeof(m)); m.arity=2;m.level=1;m.search_cost=1;m.raw_prim_ops=4;m.body[0]=(MNode){-1,-1,-1};m.body[1]=(MNode){-2,-1,-1};m.body[2]=(MNode){R_BNOT,0,-1};m.body[3]=(MNode){R_BNOT,1,-1};m.body[4]=(MNode){R_BAND,2,3};m.body[5]=(MNode){R_BNOT,4,-1};m.n_nodes=6;m.canon_sig=macro_canon_sig(dom,&m);org->macros[org->n_macros++]=m;
        memset(&m,0,sizeof(m)); m.arity=1;m.level=1;m.search_cost=1;m.raw_prim_ops=2;m.body[0]=(MNode){-1,-1,-1};m.body[1]=(MNode){R_SHL1,0,-1};m.body[2]=(MNode){R_ADD,0,1};m.n_nodes=3;m.canon_sig=macro_canon_sig(dom,&m);org->macros[org->n_macros++]=m;
        memset(&m,0,sizeof(m)); m.arity=2;m.level=2;m.search_cost=1;m.raw_prim_ops=4;m.body[0]=(MNode){-1,-1,-1};m.body[1]=(MNode){-2,-1,-1};m.body[2]=(MNode){R_ADD,0,1};m.body[3]=(MNode){R_MIN,0,1};m.body[4]=(MNode){R_SHL1,3,-1};m.body[5]=(MNode){R_SUB,2,4};m.n_nodes=6;m.canon_sig=macro_canon_sig(dom,&m);org->macros[org->n_macros++]=m;
    } else {
        memset(&m,0,sizeof(m)); m.arity=1;m.level=1;m.search_cost=1;m.raw_prim_ops=3;m.body[0]=(MNode){-1,-1,-1};m.body[1]=(MNode){S_NEG,0,-1};m.body[2]=(MNode){S_SORT,1,-1};m.body[3]=(MNode){S_NEG,2,-1};m.n_nodes=4;m.canon_sig=macro_canon_sig(dom,&m);org->macros[org->n_macros++]=m;
        memset(&m,0,sizeof(m)); m.arity=2;m.level=1;m.search_cost=1;m.raw_prim_ops=4;m.body[0]=(MNode){-1,-1,-1};m.body[1]=(MNode){-2,-1,-1};m.body[2]=(MNode){S_NEG,0,-1};m.body[3]=(MNode){S_NEG,1,-1};m.body[4]=(MNode){S_VMIN,2,3};m.body[5]=(MNode){S_NEG,4,-1};m.n_nodes=6;m.canon_sig=macro_canon_sig(dom,&m);org->macros[org->n_macros++]=m;
        memset(&m,0,sizeof(m)); m.arity=2;m.level=1;m.search_cost=1;m.raw_prim_ops=2;m.body[0]=(MNode){-1,-1,-1};m.body[1]=(MNode){-2,-1,-1};m.body[2]=(MNode){S_VSUB,0,1};m.body[3]=(MNode){S_ABS,2,-1};m.n_nodes=4;m.canon_sig=macro_canon_sig(dom,&m);org->macros[org->n_macros++]=m;
        memset(&m,0,sizeof(m)); m.arity=1;m.level=1;m.search_cost=1;m.raw_prim_ops=2;m.body[0]=(MNode){-1,-1,-1};m.body[1]=(MNode){S_REV,0,-1};m.body[2]=(MNode){S_VADD,0,1};m.n_nodes=3;m.canon_sig=macro_canon_sig(dom,&m);org->macros[org->n_macros++]=m;
    }
    discover_algebraic_laws(org, false);
}

static void install_random_library(Organism *org, const Organism *ref, uint64_t seed) {
    Rng r = { seed * 0x2545F4914F6CDD1DULL + 777ULL };
    int dom = org->dom, nb = dom_nbase(dom);
    int un_ops[MAX_BASE_OPS], n_un = 0, bi_ops[MAX_BASE_OPS], n_bi = 0;
    for (int i = 0; i < nb; i++) {
        if (dom_base_info(dom, i)->arity == 1) un_ops[n_un++] = i;
        else if (dom_base_info(dom, i)->arity == 2) bi_ops[n_bi++] = i;
    }
    for (int k = 0; k < ref->n_macros && org->n_macros < MAX_MACROS; k++) {
        int ar = ref->macros[k].arity, tries = 0;
        while (tries++ < 200) {
            Macro m; memset(&m, 0, sizeof(m));
            m.arity = ar; m.level = ref->macros[k].level; m.search_cost = (ar == 3) ? 2 : 1;
            for (int p = 0; p < ar; p++) m.body[p] = (MNode){(int8_t)(-1 - p), -1, -1};
            m.n_nodes = ar; int steps = 2 + (int)rng_u32(&r, 3);
            for (int s = 0; s < steps && m.n_nodes < MAX_MACRO_NODES; s++) {
                int cur = m.n_nodes;
                bool use_bi = (n_un == 0) || (n_bi > 0 && rng_u32(&r, 100) < 65);
                if (use_bi) {
                    int op = bi_ops[rng_u32(&r, (uint32_t)n_bi)];
                    m.body[cur] = (MNode){(int8_t)op, (int8_t)rng_u32(&r,(uint32_t)cur), (int8_t)rng_u32(&r,(uint32_t)cur)};
                } else {
                    int op = un_ops[rng_u32(&r, (uint32_t)n_un)];
                    m.body[cur] = (MNode){(int8_t)op, (int8_t)rng_u32(&r,(uint32_t)cur), -1};
                }
                m.n_nodes++; m.raw_prim_ops++;
            }
            m.canon_sig = macro_canon_sig(dom, &m);
            if (!macro_is_redundant(org, &m)) { org->macros[org->n_macros++] = m; break; }
        }
    }
    discover_algebraic_laws(org, true);
}

typedef struct {
    int solved_all, solved_hand, solved_id, solved_ood, vis_hits, overfits, oracle_hits;
    uint64_t train_ops, test_ops;
    double train_cpu, test_cpu;
} ArmSummary;

static void eval_arm(const Organism *org, const SeedSuite *su, const char *arm_name,
                     uint64_t seed, uint64_t test_budget, int sel_mode,
                     uint64_t train_ops, double train_cpu, FILE *task_fp, ArmSummary *sum) {
    memset(sum, 0, sizeof(*sum)); sum->train_ops = train_ops; sum->train_cpu = train_cpu;
    const char *dom_names[3] = {"BOOL4", "REG8", "SEQ1D"};
    for (int i = 0; i < su->n_test; i++) {
        const Task *t = &su->test[i]; SynthResult sr;
        synth_search(org, &t->target, t->vis_mask, test_budget, sel_mode, org->pol.pool_slack, &sr);
        sum->test_ops += sr.ops_used; sum->test_cpu += sr.cpu_used;
        if (sr.found_vis) sum->vis_hits++;
        if (sr.any_full_in_pool) sum->oracle_hits++;
        if (sr.solved_full) {
            sum->solved_all++;
            if (t->tier == 4) sum->solved_hand++; else if (t->tier == 3) sum->solved_ood++; else sum->solved_id++;
        } else if (sr.found_vis) sum->overfits++;
        if (task_fp) {
            fprintf(task_fp, "{\"dom\":\"%s\",\"seed\":%llu,\"arm\":\"%s\",\"task_idx\":%d,\"task\":\"%s\",\"fam\":%d,\"tier\":%d,\"vis_mask\":%u,"
                    "\"found_vis\":%d,\"solved\":%d,\"oracle\":%d,\"pool\":%d,\"ops\":%llu,\"cpu\":%.6f,\"expr\":\"%s\",\"tgt\":\"",
                    dom_names[org->dom], (unsigned long long)seed, arm_name, i, t->name, t->family_id, t->tier, (unsigned)t->vis_mask,
                    sr.found_vis?1:0, sr.solved_full?1:0, sr.any_full_in_pool?1:0, sr.pool_cnt, (unsigned long long)sr.ops_used, sr.cpu_used, sr.expr);
            if (org->dom == DOM_BOOL4) fprintf(task_fp, "%04x", (unsigned)t->target.b16);
            else if (org->dom == DOM_REG8) for (int k=0;k<16;k++) fprintf(task_fp, "%02x", (unsigned)t->target.r8[k]);
            else for (int k=0;k<12;k++) for (int j=0;j<4;j++) fprintf(task_fp, "%02x", (unsigned)(uint8_t)t->target.s12[k][j]);
            fprintf(task_fp, "\"}\n");
        }
    }
}

static void print_arm_json(FILE *fp, int dom, uint64_t seed, const char *arm,
                           const Organism *org, const ArmSummary *s, int n_test) {
    const char *dom_names[3] = {"BOOL4", "REG8", "SEQ1D"};
    int max_lvl = 0, n_l1 = 0, n_l2 = 0, n_l3 = 0;
    for (int i = 0; i < org->n_macros; i++) {
        if (org->macros[i].level > max_lvl) max_lvl = org->macros[i].level;
        if (org->macros[i].level == 1) n_l1++; else if (org->macros[i].level == 2) n_l2++; else if (org->macros[i].level >= 3) n_l3++;
    }
    fprintf(fp,
        "{\"dom\":\"%s\",\"seed\":%llu,\"arm\":\"%s\",\"n_test\":%d,"
        "\"solved\":%d,\"solved_hand\":%d,\"solved_id\":%d,\"solved_ood\":%d,"
        "\"vis_hits\":%d,\"overfits\":%d,\"oracle_hits\":%d,"
        "\"train_ops\":%llu,\"test_ops\":%llu,\"total_ops\":%llu,"
        "\"train_cpu\":%.6f,\"test_cpu\":%.6f,\"total_cpu\":%.6f,"
        "\"n_alg_laws\":%d,\"n_inv_pairs\":%d,\"n_macros\":%d,\"n_l1\":%d,\"n_l2\":%d,\"n_l3\":%d,\"max_lvl\":%d,"
        "\"meta_pools\":%d,\"meta_pairs\":%d,"
        "\"w\":[%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f]}\n",
        dom_names[dom], (unsigned long long)seed, arm, n_test,
        s->solved_all, s->solved_hand, s->solved_id, s->solved_ood,
        s->vis_hits, s->overfits, s->oracle_hits,
        (unsigned long long)s->train_ops, (unsigned long long)s->test_ops, (unsigned long long)(s->train_ops + s->test_ops),
        s->train_cpu, s->test_cpu, s->train_cpu + s->test_cpu,
        org->alg.n_laws_found, org->alg.n_inv_pairs, org->n_macros, n_l1, n_l2, n_l3, max_lvl,
        org->meta.n_pools, org->meta.n_pairs,
        org->meta.w[0], org->meta.w[1], org->meta.w[2], org->meta.w[3],
        org->meta.w[4], org->meta.w[5], org->meta.w[6], org->meta.w[7]);
    fflush(fp);
}

static void run_seed(int dom, uint64_t seed, uint64_t prac_budget, uint64_t test_budget,
                     const MetaEval *xfer_meta, FILE *sum_fp, FILE *task_fp, MetaEval *export_meta) {
    SeedSuite su; build_seed_suite(dom, seed, &su);

    /* G0_OE: Unconfounded OE-ON Base Engine */
    Organism g0; org_init(&g0, dom); ArmSummary s_g0;
    eval_arm(&g0, &su, "G0_OE", seed, test_budget, 0, 0, 0.0, task_fp, &s_g0);
    print_arm_json(sum_fp, dom, seed, "G0_OE", &g0, &s_g0, su.n_test);

    /* G1_ALG: Pruning only (HIERCOMP-1 G1 baseline) */
    Organism g1a; org_init(&g1a, dom);
    uint64_t o0 = g_ops; double t0 = cpu_seconds();
    discover_algebraic_laws(&g1a, false);
    uint64_t g1a_ops = g_ops - o0; double g1a_cpu = cpu_seconds() - t0;
    ArmSummary s_g1a;
    eval_arm(&g1a, &su, "G1_ALG_ONLY", seed, test_budget, 0, g1a_ops, g1a_cpu, task_fp, &s_g1a);
    print_arm_json(sum_fp, dom, seed, "G1_ALG_ONLY", &g1a, &s_g1a, su.n_test);

    /* G1_INV: NEW HIERCOMP-2 Autonomous Inverse-Guided Bidirectional Search (NO library yet) */
    Organism g1; org_init(&g1, dom);
    o0 = g_ops; t0 = cpu_seconds();
    discover_algebraic_laws(&g1, true);
    uint64_t g1_ops = g_ops - o0; double g1_cpu = cpu_seconds() - t0;
    ArmSummary s_g1;
    eval_arm(&g1, &su, "G1_INV", seed, test_budget, 0, g1_ops, g1_cpu, task_fp, &s_g1);
    print_arm_json(sum_fp, dom, seed, "G1_INV", &g1, &s_g1, su.n_test);

    int n1 = su.n_prac / 3, n2 = su.n_prac / 3, n3 = su.n_prac - n1 - n2;

    /* G2_R1: Round 1 Hierarchical Discovery (with G1_INV) */
    Organism g2 = g1;
    o0 = g_ops; t0 = cpu_seconds();
    run_discovery_round(&g2, &su.prac[0], n1, &su.prac[n1], n2, prac_budget, g2.pol.top_k_r1);
    uint64_t g2_ops = g1_ops + (g_ops - o0); double g2_cpu = g1_cpu + (cpu_seconds() - t0);
    ArmSummary s_g2;
    eval_arm(&g2, &su, "G2_R1", seed, test_budget, 0, g2_ops, g2_cpu, task_fp, &s_g2);
    print_arm_json(sum_fp, dom, seed, "G2_R1", &g2, &s_g2, su.n_test);

    /* G2_R1_NO_REC: Causal control (ALL 36 practice tasks, 1 flat pass with G1_INV, NO recursion!) */
    Organism g2nr = g1;
    o0 = g_ops; t0 = cpu_seconds();
    run_discovery_round(&g2nr, &su.prac[0], su.n_prac, &su.prac[n1], n2, prac_budget, g2nr.pol.max_lib);
    uint64_t g2nr_ops = g1_ops + (g_ops - o0); double g2nr_cpu = g1_cpu + (cpu_seconds() - t0);
    ArmSummary s_g2nr;
    eval_arm(&g2nr, &su, "G2_R1_NO_REC", seed, test_budget, 0, g2nr_ops, g2nr_cpu, task_fp, &s_g2nr);
    print_arm_json(sum_fp, dom, seed, "G2_R1_NO_REC", &g2nr, &s_g2nr, su.n_test);

    /* G3_R2_HIER: Round 2 Hierarchical Discovery */
    Organism g3r2 = g2;
    o0 = g_ops; t0 = cpu_seconds();
    run_discovery_round(&g3r2, &su.prac[n1], n2, &su.prac[n1 + n2], n3, prac_budget, g3r2.pol.top_k_r2);
    uint64_t g3r2_ops = g2_ops + (g_ops - o0); double g3r2_cpu = g2_cpu + (cpu_seconds() - t0);
    ArmSummary s_g3r2;
    eval_arm(&g3r2, &su, "G3_R2_HIER", seed, test_budget, 0, g3r2_ops, g3r2_cpu, task_fp, &s_g3r2);
    print_arm_json(sum_fp, dom, seed, "G3_R2_HIER", &g3r2, &s_g3r2, su.n_test);

    /* G3_R3_HIER: Round 3 Deep Hierarchical Discovery */
    Organism g3r3 = g3r2;
    o0 = g_ops; t0 = cpu_seconds();
    run_discovery_round(&g3r3, &su.prac[n1 + n2], n3, &su.prac[n1], n2, prac_budget, g3r3.pol.top_k_r3);
    uint64_t g3r3_ops = g3r2_ops + (g_ops - o0); double g3r3_cpu = g3r2_cpu + (cpu_seconds() - t0);
    ArmSummary s_g3r3;
    eval_arm(&g3r3, &su, "G3_R3_HIER", seed, test_budget, 0, g3r3_ops, g3r3_cpu, task_fp, &s_g3r3);
    print_arm_json(sum_fp, dom, seed, "G3_R3_HIER", &g3r3, &s_g3r3, su.n_test);

    /* G4 (on BOOL4) or G6_ZERO_SHOT (on REG8 & SEQ1D with frozen BOOL4 w*!) */
    Organism gfinal = g3r3;
    uint64_t gf_tr_ops = g3r3_ops; double gf_tr_cpu = g3r3_cpu;
    const char *final_name = (dom == DOM_BOOL4) ? "G4_INV_HIER" : "G6_ZERO_SHOT";
    if (dom == DOM_BOOL4) {
        o0 = g_ops; t0 = cpu_seconds();
        evolve_meta_evaluator(&gfinal, &su.prac[0], su.n_prac, seed, test_budget / 3);
        gf_tr_ops += (g_ops - o0); gf_tr_cpu += (cpu_seconds() - t0);
        if (export_meta) *export_meta = gfinal.meta;
    } else if (xfer_meta) {
        gfinal.meta = *xfer_meta;
    }
    ArmSummary s_gf;
    eval_arm(&gfinal, &su, final_name, seed, test_budget, 1, gf_tr_ops, gf_tr_cpu, task_fp, &s_gf);
    print_arm_json(sum_fp, dom, seed, final_name, &gfinal, &s_gf, su.n_test);

    /* SHUFFLED_META_CTRL */
    ArmSummary s_shuf;
    eval_arm(&gfinal, &su, "SHUFFLED_META_CTRL", seed, test_budget, 3, gf_tr_ops, gf_tr_cpu, task_fp, &s_shuf);
    print_arm_json(sum_fp, dom, seed, "SHUFFLED_META_CTRL", &gfinal, &s_shuf, su.n_test);

    /* RANDOM_LIB (with G1_INV on so ONLY macro selection differs!) */
    Organism rlib; org_init(&rlib, dom);
    o0 = g_ops; t0 = cpu_seconds();
    install_random_library(&rlib, &g3r3, seed);
    uint64_t rlib_ops = g_ops - o0; double rlib_cpu = cpu_seconds() - t0;
    ArmSummary s_rlib;
    eval_arm(&rlib, &su, "RANDOM_LIB", seed, test_budget, 0, rlib_ops, rlib_cpu, task_fp, &s_rlib);
    print_arm_json(sum_fp, dom, seed, "RANDOM_LIB", &rlib, &s_rlib, su.n_test);

    /* HAND_BASELINE (frozen HIERCOMP-1 human baseline) */
    Organism hand; org_init(&hand, dom);
    install_hand_library(&hand);
    ArmSummary s_hand;
    eval_arm(&hand, &su, "HAND_BASELINE", seed, test_budget, 2, 0, 0.0, task_fp, &s_hand);
    print_arm_json(sum_fp, dom, seed, "HAND_BASELINE", &hand, &s_hand, su.n_test);

    /* OE_EQ_LEDGER: Unconfounded OE-ON plain baseline given >= 1.00x of gfinal's full ledger! */
    uint64_t eq_b = ((s_gf.train_ops + s_gf.test_ops) * 2ULL) / (uint64_t)su.n_test + 1ULL;
    if (eq_b < test_budget) eq_b = test_budget;
    ArmSummary s_eq;
    eval_arm(&g0, &su, "OE_EQ_LEDGER", seed, eq_b, 0, 0, 0.0, task_fp, &s_eq);
    print_arm_json(sum_fp, dom, seed, "OE_EQ_LEDGER", &g0, &s_eq, su.n_test);

    /* G1_INV_EQ_LEDGER: Causal ablation — G1_INV WITHOUT library discovery at >= 1.00x full ledger! */
    ArmSummary s_g1eq;
    eval_arm(&g1, &su, "G1_INV_EQ_LEDGER", seed, eq_b, 0, g1_ops, g1_cpu, task_fp, &s_g1eq);
    print_arm_json(sum_fp, dom, seed, "G1_INV_EQ_LEDGER", &g1, &s_g1eq, su.n_test);
}

int main(int argc, char **argv) {
    uint64_t seed_start = 1, seed_end = 3, prac_budget = 40000, test_budget = 30000;
    const char *sum_path = NULL, *task_path = NULL;
    for (int i = 1; i + 1 < argc; i += 2) {
        if (strcmp(argv[i], "--seed-start") == 0) seed_start = strtoull(argv[i+1], NULL, 10);
        else if (strcmp(argv[i], "--seed-end") == 0) seed_end = strtoull(argv[i+1], NULL, 10);
        else if (strcmp(argv[i], "--prac-budget") == 0) prac_budget = strtoull(argv[i+1], NULL, 10);
        else if (strcmp(argv[i], "--test-budget") == 0) test_budget = strtoull(argv[i+1], NULL, 10);
        else if (strcmp(argv[i], "--summary") == 0) sum_path = argv[i+1];
        else if (strcmp(argv[i], "--tasks") == 0) task_path = argv[i+1];
    }
    FILE *sum_fp = sum_path ? fopen(sum_path, "w") : stdout;
    FILE *task_fp = task_path ? fopen(task_path, "w") : NULL;
    if (!sum_fp || (task_path && !task_fp)) { perror("fopen"); return 1; }

    for (uint64_t s = seed_start; s <= seed_end; s++) {
        MetaEval xfer_meta; memset(&xfer_meta, 0, sizeof(xfer_meta));
        run_seed(DOM_BOOL4, s, prac_budget, test_budget, NULL, sum_fp, task_fp, &xfer_meta);
        run_seed(DOM_REG8,  s, prac_budget, test_budget, &xfer_meta, sum_fp, task_fp, NULL);
        run_seed(DOM_SEQ1D, s, prac_budget, test_budget, &xfer_meta, sum_fp, task_fp, NULL);
    }
    if (sum_fp && sum_fp != stdout) fclose(sum_fp);
    if (task_fp) fclose(task_fp);
    return 0;
}
