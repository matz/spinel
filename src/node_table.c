#include "node_table.h"
#include "types.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void nt_watch_note(NodeTable *nt, int id) {
  if (nt->nwatched && nt->watched[nt->nwatched - 1] == id) return;
  SP_VEC_ENSURE(nt->watched, nt->cwatched, nt->nwatched + 1, 256);
  nt->watched[nt->nwatched++] = id;
}
void nt_watch_stop(NodeTable *nt) {
  free(nt->watched);
  nt->watched = NULL; nt->nwatched = nt->cwatched = 0; nt->watching = nt->watch_over = 0;
}
static inline void nt_note_edited(NodeTable *nt, int id) {
  if (nt->watching) nt_watch_note(nt, id);
  if (nt->nedited && nt->edited[nt->nedited - 1] == id) return;
  if (nt->nedited == NT_EDITED_MAX) nt->edited_over = 1;
  else {
    if (!nt->edited) nt->edited = (int *)sp_xmalloc(sizeof(int) * NT_EDITED_MAX);
    nt->edited[nt->nedited++] = id;
  }
}
void nt_version_bump_unnoted(NodeTable *nt) { nt->version++; nt->lit_str_ver++; nt->edited_over = 1; nt->watch_over = 1; }
static inline int nt_is_lit_str_kind(NodeKind k) {
  return k == NK_SymbolNode || k == NK_StringNode;
}

/* ---- field append helpers ---- */

static const SpNode *node_at(const NodeTable *nt, int id);

/* Capacity overflow stops the compile rather than wrapping a size or index. */
static void nt_oom(void) {
  fprintf(stderr, "spinel: out of memory\n");
  exit(1);
}

static void ensure_cap_u16(void **buf, unsigned short *cap, int need, size_t elem) {
  if (need <= (int)*cap) return;
  if (need > 65535) nt_oom();
  int nc = *cap ? (int)*cap * 2 : 4;
  if (nc < need) nc = need;
  if (nc > 65535) nc = 65535;
  *buf = sp_xrealloc(*buf, (size_t)nc * elem);
  *cap = (unsigned short)nc;
}

static void ensure_cap_u8(void **buf, unsigned char *cap, int need, size_t elem) {
  if (need <= (int)*cap) return;
  if (need > 255) nt_oom();
  int nc = *cap ? (int)*cap * 2 : 4;
  if (nc < need) nc = need;
  if (nc > 255) nc = 255;
  *buf = sp_xrealloc(*buf, (size_t)nc * elem);
  *cap = (unsigned char)nc;
}

/* Sentinel key in SpNode.s for the rare F-line "content" string (FloatNode),
   chosen with a leading 0x01 byte so it never collides with any AST S-field. */
#define NT_CONTENT_KEY "\001content"
#define NT_CONTENT_KEY_LEN (sizeof(NT_CONTENT_KEY) - 1)

/* A copy of the n bytes at s, NUL-terminated. */
static char *dup_n(const char *s, size_t n) {
  char *p = sp_xmalloc(n + 1);
  memcpy(p, s, n);
  p[n] = '\0';
  return p;
}

/* A string the table no longer holds, kept until the table is freed: a
   caller up the stack may hold the pointer nt_str or nt_type answered for
   it (node_table.h, NodeTable.str_retired). */
static void nt_retire(NodeTable *nt, char *s) {
  if (!s) return;
  SP_VEC_ENSURE(nt->str_retired, nt->cstr_retired, nt->nstr_retired + 1, 64);
  nt->str_retired[nt->nstr_retired++] = s;
}

const char *const NT_CFLAG_KEYS[NT_CF_COUNT] = {
  "ignore_visibility", "safe_nav", "attr_write", "vcall", "dyn_arm", "self_call",
  "fzl", "self_made", "made_to_a", "kernel_recv", "root_anchored", "stands_written",
  "alias_forwarder", "implicit_it", "vis_enforce", "send_blind"
};

/* Sorted node-type names; index i corresponds to enum value (i + 1) because
   NK_NONE = 0 precedes the X-macro entries. The X-macro list is alphabetically
   sorted, so this array is sorted and bsearch-able. */
const char *const sp_kind_names[] = {
#define X(n) #n,
  SP_NODE_KINDS(X)
#undef X
};

const uint32_t nt_nk_traits[NK__COUNT] = {
  /* Local variables */
  [NK_LocalVariableReadNode]          = NTK_LOCAL | NTK_READ,
  [NK_LocalVariableWriteNode]         = NTK_LOCAL | NTK_PLAIN_W,
  [NK_LocalVariableOrWriteNode]       = NTK_LOCAL | NTK_OR_W,
  [NK_LocalVariableAndWriteNode]      = NTK_LOCAL | NTK_AND_W,
  [NK_LocalVariableOperatorWriteNode] = NTK_LOCAL | NTK_OP_W,
  [NK_LocalVariableTargetNode]        = NTK_LOCAL | NTK_TARGET,
  /* Instance variables */
  [NK_InstanceVariableReadNode]          = NTK_IVAR | NTK_READ,
  [NK_InstanceVariableWriteNode]         = NTK_IVAR | NTK_PLAIN_W,
  [NK_InstanceVariableOrWriteNode]       = NTK_IVAR | NTK_OR_W,
  [NK_InstanceVariableAndWriteNode]      = NTK_IVAR | NTK_AND_W,
  [NK_InstanceVariableOperatorWriteNode] = NTK_IVAR | NTK_OP_W,
  [NK_InstanceVariableTargetNode]        = NTK_IVAR | NTK_TARGET,
  /* Class variables */
  [NK_ClassVariableReadNode]          = NTK_CVAR | NTK_READ,
  [NK_ClassVariableWriteNode]         = NTK_CVAR | NTK_PLAIN_W,
  [NK_ClassVariableOrWriteNode]       = NTK_CVAR | NTK_OR_W,
  [NK_ClassVariableAndWriteNode]      = NTK_CVAR | NTK_AND_W,
  [NK_ClassVariableOperatorWriteNode] = NTK_CVAR | NTK_OP_W,
  [NK_ClassVariableTargetNode]        = NTK_CVAR | NTK_TARGET,
  /* Global variables */
  [NK_GlobalVariableReadNode]          = NTK_GVAR | NTK_READ,
  [NK_GlobalVariableWriteNode]         = NTK_GVAR | NTK_PLAIN_W,
  [NK_GlobalVariableOrWriteNode]       = NTK_GVAR | NTK_OR_W,
  [NK_GlobalVariableAndWriteNode]      = NTK_GVAR | NTK_AND_W,
  [NK_GlobalVariableOperatorWriteNode] = NTK_GVAR | NTK_OP_W,
  [NK_GlobalVariableTargetNode]        = NTK_GVAR | NTK_TARGET,
  /* Constants */
  [NK_ConstantReadNode]          = NTK_CONST | NTK_READ,
  [NK_ConstantWriteNode]         = NTK_CONST | NTK_PLAIN_W,
  [NK_ConstantOrWriteNode]       = NTK_CONST | NTK_OR_W,
  [NK_ConstantAndWriteNode]      = NTK_CONST | NTK_AND_W,
  [NK_ConstantOperatorWriteNode] = NTK_CONST | NTK_OP_W,
  [NK_ConstantTargetNode]        = NTK_CONST | NTK_TARGET,
  /* Constant paths */
  [NK_ConstantPathNode]              = NTK_CPATH | NTK_READ,
  [NK_ConstantPathWriteNode]         = NTK_CPATH | NTK_PLAIN_W,
  [NK_ConstantPathOrWriteNode]       = NTK_CPATH | NTK_OR_W,
  [NK_ConstantPathAndWriteNode]      = NTK_CPATH | NTK_AND_W,
  [NK_ConstantPathOperatorWriteNode] = NTK_CPATH | NTK_OP_W,
  [NK_ConstantPathTargetNode]        = NTK_CPATH | NTK_TARGET,
  /* Index / Call compound writes & targets */
  [NK_IndexOrWriteNode]       = NTK_INDEX_W | NTK_OR_W,
  [NK_IndexAndWriteNode]      = NTK_INDEX_W | NTK_AND_W,
  [NK_IndexOperatorWriteNode] = NTK_INDEX_W | NTK_OP_W,
  [NK_IndexTargetNode]        = NTK_INDEX_W | NTK_TARGET,
  [NK_CallOrWriteNode]        = NTK_CALL_W | NTK_OR_W,
  [NK_CallAndWriteNode]       = NTK_CALL_W | NTK_AND_W,
  [NK_CallOperatorWriteNode]  = NTK_CALL_W | NTK_OP_W,
  [NK_CallTargetNode]         = NTK_CALL_W | NTK_TARGET,
  /* Multi / Match writes & targets */
  [NK_MultiWriteNode]  = NTK_MULTI_W,
  [NK_MatchWriteNode]  = NTK_MULTI_W,
  [NK_MultiTargetNode] = NTK_TARGET,
  /* Literals */
  [NK_NilNode]               = NTK_SIMPLE_LIT,
  [NK_TrueNode]              = NTK_SIMPLE_LIT,
  [NK_FalseNode]             = NTK_SIMPLE_LIT,
  [NK_IntegerNode]           = NTK_SIMPLE_LIT,
  [NK_FloatNode]             = NTK_SIMPLE_LIT,
  [NK_StringNode]            = NTK_SIMPLE_LIT,
  [NK_SymbolNode]            = NTK_SIMPLE_LIT,
  [NK_RationalNode]          = NTK_EXTRA_LIT,
  [NK_ImaginaryNode]         = NTK_EXTRA_LIT,
  [NK_RegularExpressionNode] = NTK_EXTRA_LIT,
  [NK_SourceFileNode]        = NTK_EXTRA_LIT,
  [NK_SourceLineNode]        = NTK_EXTRA_LIT,
  [NK_SourceEncodingNode]    = NTK_EXTRA_LIT,
  /* Calls & control flow */
  [NK_CallNode]            = NTK_CALL,
  [NK_SuperNode]           = NTK_CALL | NTK_SUPER,
  [NK_ForwardingSuperNode] = NTK_CALL | NTK_SUPER,
  [NK_YieldNode]           = NTK_CALL,
  [NK_BreakNode]           = NTK_JUMP,
  [NK_NextNode]            = NTK_JUMP,
  [NK_RedoNode]            = NTK_JUMP,
  [NK_RetryNode]           = NTK_JUMP,
  [NK_ReturnNode]          = NTK_JUMP,
  [NK_WhileNode]           = NTK_LOOP,
  [NK_UntilNode]           = NTK_LOOP,
  [NK_ForNode]             = NTK_LOOP,
  [NK_IfNode]              = NTK_COND,
  [NK_UnlessNode]          = NTK_COND,
  [NK_AndNode]             = NTK_LOGICAL,
  [NK_OrNode]              = NTK_LOGICAL,
  /* Scopes, blocks, declarations */
  [NK_DefNode]                 = NTK_DEF_SCOPE,
  [NK_ClassNode]               = NTK_DEF_SCOPE,
  [NK_ModuleNode]              = NTK_DEF_SCOPE,
  [NK_SingletonClassNode]      = NTK_DEF_SCOPE,
  [NK_BlockNode]               = NTK_BLOCK,
  [NK_LambdaNode]              = NTK_BLOCK,
  [NK_AliasMethodNode]         = NTK_MOD_STMT,
  [NK_AliasGlobalVariableNode] = NTK_MOD_STMT,
  [NK_UndefNode]               = NTK_MOD_STMT,
  /* Parameters */
  [NK_BlockParameterNode]           = NTK_PARAM,
  [NK_ForwardingParameterNode]      = NTK_PARAM,
  [NK_KeywordRestParameterNode]     = NTK_PARAM,
  [NK_NoKeywordsParameterNode]      = NTK_PARAM,
  [NK_OptionalKeywordParameterNode] = NTK_PARAM,
  [NK_OptionalParameterNode]        = NTK_PARAM,
  [NK_RequiredKeywordParameterNode] = NTK_PARAM,
  [NK_RequiredParameterNode]        = NTK_PARAM,
  [NK_RestParameterNode]            = NTK_PARAM,
  /* Containers */
  [NK_ArrayNode]       = NTK_CONTAINER,
  [NK_HashNode]        = NTK_CONTAINER,
  [NK_KeywordHashNode] = NTK_CONTAINER,
};

static int sp_kind_cmp(const void *a, const void *b) {
  return strcmp((const char *)a, *(const char *const *)b);
}

static NodeKind sp_kind_from_name(const char *type) {
  if (!type || !*type) return NK_NONE;
  const char *const *hit = (const char *const *)bsearch(
      type, sp_kind_names, sizeof sp_kind_names / sizeof sp_kind_names[0],
      sizeof sp_kind_names[0], sp_kind_cmp);
  return hit ? (NodeKind)((hit - sp_kind_names) + 1) : NK_NONE;
}

static inline const char *sp_kind_str(unsigned char k) {
  return k ? sp_kind_names[k - 1] : NULL;
}

/* Arena-backed interned symbol table owned by a NodeTable.
   Assigns dense SpSymId values (1..n, 0 = SP_SYM_NONE) to AST identifiers,
   field keys, and short string values. Strings live in 64 KiB arena chunks so
   pointers stay immortal until nt_free with zero per-string malloc/free. */
#define NT_SYM_CHUNK_SIZE (65536u - 32u)
struct NtArenaChunk {
  struct NtArenaChunk *next;
  size_t used, cap;
  char data[];
};
struct NtSymTable {
  char **cstr;
  size_t *len;
  unsigned *hash;
  BnTraits *traits;
  SpSymId *slots;
  int n, cap, hcap;
  /* Bit `id` (for 1 <= id < SYM__COUNT) is set once the program actually
     interns that pre-seeded well-known symbol, so nt_sym_lookup stays
     faithful to whether the string appeared in the program. */
  uint64_t seen_wk[4];
  struct NtArenaChunk *chunks;
};

static char *nt_sym_arena_dup(struct NtSymTable *t, const char *s, size_t len) {
  size_t need = len + 1;
  if (!t->chunks || t->chunks->used + need > t->chunks->cap) {
    if (need > 8192) {
      struct NtArenaChunk *big = sp_xmalloc(sizeof(struct NtArenaChunk) + need);
      big->used = need; big->cap = need;
      if (t->chunks) { big->next = t->chunks->next; t->chunks->next = big; }
      else { big->next = NULL; t->chunks = big; }
      if (len) memcpy(big->data, s, len);
      big->data[len] = '\0';
      return big->data;
    }
    struct NtArenaChunk *ch = sp_xmalloc(sizeof(struct NtArenaChunk) + NT_SYM_CHUNK_SIZE);
    ch->used = 0; ch->cap = NT_SYM_CHUNK_SIZE;
    ch->next = t->chunks;
    t->chunks = ch;
  }
  char *dst = t->chunks->data + t->chunks->used;
  t->chunks->used += need;
  if (len) memcpy(dst, s, len);
  dst[len] = '\0';
  return dst;
}

static void nt_sym_sync(NodeTable *nt, struct NtSymTable *t) {
  nt->sym_cstr = (const char *const *)t->cstr;
  nt->sym_len = t->len;
  nt->sym_hash = t->hash;
  nt->sym_traits = t->traits;
  nt->sym_count = t->n;
}

static const struct { const char *str; size_t len; } sp_wk_syms[] = {
#define X(id, s) { s, sizeof(s) - 1 },
  SP_WELL_KNOWN_SYMS(X)
#undef X
};

/* The compiler builds temporary tables for snippet parses. Cache only
   spelling-derived metadata, leaving probing and seen bits per table.
   Initialize alongside the lazy builtin traits table. */
typedef struct { unsigned hash; BnTraits traits; } NtSymSeed;
static const NtSymSeed *nt_sym_seeds(void) {
  static NtSymSeed seeds[SYM__COUNT];
  static int ready;
  if (!ready) {
    for (int id = 1; id < SYM__COUNT; id++) {
      const char *s = sp_wk_syms[id - 1].str;
      seeds[id].hash = sp_strnhash(s, (unsigned)sp_wk_syms[id - 1].len);
      seeds[id].traits = bn_traits_of(s);
    }
    ready = 1;
  }
  return seeds;
}

static uint64_t nt_sym_next_id = 0;

static struct NtSymTable *nt_sym_init(NodeTable *nt) {
  struct NtSymTable *t = sp_xcalloc(1, sizeof *t);
  t->cap = 512;
  t->hcap = 1024;
  t->cstr = sp_xcalloc((size_t)t->cap, sizeof *t->cstr);
  t->len = sp_xcalloc((size_t)t->cap, sizeof *t->len);
  t->hash = sp_xcalloc((size_t)t->cap, sizeof *t->hash);
  t->traits = sp_xcalloc((size_t)t->cap, sizeof *t->traits);
  t->slots = sp_xcalloc((size_t)t->hcap, sizeof *t->slots);
  unsigned mask = (unsigned)(t->hcap - 1);
  const NtSymSeed *seeds = nt_sym_seeds();
  /* Pre-seed well-known symbols at fixed ids 1..SYM__COUNT-1 (seen_wk stays 0
     until nt_sym_intern sees each symbol). */
  for (int i = 0; i < (int)(sizeof sp_wk_syms / sizeof sp_wk_syms[0]); i++) {
    int nid = i + 1;
    const char *s = sp_wk_syms[i].str;
    size_t len = sp_wk_syms[i].len;
    unsigned h = seeds[nid].hash;
    unsigned idx = h & mask;
    while (t->slots[idx]) idx = (idx + 1) & mask;
    t->cstr[nid] = (char *)s;
    t->len[nid] = len;
    t->hash[nid] = h;
    t->traits[nid] = seeds[nid].traits;
    t->slots[idx] = (SpSymId)nid;
  }
  t->n = SYM__COUNT - 1;
  nt->syms = t;
  nt->sym_table_id = ++nt_sym_next_id;
  nt_sym_sync(nt, t);
  return t;
}

SpSymId nt_sym_intern(NodeTable *nt, const char *s, size_t len) {
  if (!s) { s = ""; len = 0; }
  struct NtSymTable *t = nt->syms ? nt->syms : nt_sym_init(nt);
  if ((t->n + 2) * 2 > t->hcap) {
    if (t->hcap > INT_MAX / 2) nt_oom();
    int nh = t->hcap * 2;
    SpSymId *ns = sp_xcalloc((size_t)nh, sizeof *ns);
    unsigned nmask = (unsigned)(nh - 1);
    for (int id = 1; id <= t->n; id++) {
      unsigned idx = t->hash[id] & nmask;
      while (ns[idx]) idx = (idx + 1) & nmask;
      ns[idx] = (SpSymId)id;
    }
    free(t->slots);
    t->slots = ns;
    t->hcap = nh;
  }
  unsigned h = sp_strnhash(s, (unsigned)len);
  unsigned mask = (unsigned)(t->hcap - 1);
  unsigned idx = h & mask;
  while (t->slots[idx]) {
    SpSymId id = t->slots[idx];
    if (t->hash[id] == h && t->len[id] == len && (len == 0 || memcmp(t->cstr[id], s, len) == 0)) {
      if (id < SYM__COUNT) t->seen_wk[id >> 6] |= UINT64_C(1) << (id & 63);
      return id;
    }
    idx = (idx + 1) & mask;
  }
  int nid = t->n + 1;
  if (nid >= t->cap) {
    if (t->cap > INT_MAX / 2) nt_oom();
    int nc = t->cap * 2;
    t->cstr = sp_xrealloc(t->cstr, (size_t)nc * sizeof *t->cstr);
    t->len = sp_xrealloc(t->len, (size_t)nc * sizeof *t->len);
    t->hash = sp_xrealloc(t->hash, (size_t)nc * sizeof *t->hash);
    t->traits = sp_xrealloc(t->traits, (size_t)nc * sizeof *t->traits);
    t->cap = nc;
  }
  t->cstr[nid] = nt_sym_arena_dup(t, s, len);
  t->len[nid] = len;
  t->hash[nid] = h;
  int has_nul = len > 0 && memchr(s, '\0', len) != NULL;
  if (has_nul) nt->has_nul_str = 1;
  t->traits[nid] = !has_nul
                       ? bn_traits_of(t->cstr[nid])
                       : (BnTraits){ { 0, 0, 0 } };
  t->n = nid;
  t->slots[idx] = (SpSymId)nid;
  nt_sym_sync(nt, t);
  return (SpSymId)nid;
}

SpSymId nt_sym_find_raw(const NodeTable *nt, const char *s, size_t len) {
  if (!nt || !nt->syms || !s) return SP_SYM_NONE;
  const struct NtSymTable *t = nt->syms;
  unsigned h = sp_strnhash(s, (unsigned)len);
  unsigned mask = (unsigned)(t->hcap - 1);
  unsigned idx = h & mask;
  while (t->slots[idx]) {
    SpSymId id = t->slots[idx];
    if (t->hash[id] == h && t->len[id] == len && (len == 0 || memcmp(t->cstr[id], s, len) == 0))
      return id;
    idx = (idx + 1) & mask;
  }
  return SP_SYM_NONE;
}

SpSymId nt_sym_lookup(const NodeTable *nt, const char *s, size_t len) {
  SpSymId id = nt_sym_find_raw(nt, s, len);
  if (id != SP_SYM_NONE && id < SYM__COUNT &&
      !(nt->syms->seen_wk[id >> 6] & (UINT64_C(1) << (id & 63))))
    return SP_SYM_NONE;
  return id;
}

int nt_sym_is_ptr(const NodeTable *nt, const char *s, unsigned hash) {
  if (!nt || !nt->syms || !s) return 0;
  const struct NtSymTable *t = nt->syms;
  unsigned mask = (unsigned)(t->hcap - 1);
  for (unsigned idx = hash & mask; t->slots[idx]; idx = (idx + 1) & mask) {
    SpSymId id = t->slots[idx];
    if (t->hash[id] == hash && t->cstr[id] == s) return 1;
  }
  return 0;
}

static void nt_sym_free(struct NtSymTable *t) {
  if (!t) return;
  for (struct NtArenaChunk *ch = t->chunks; ch; ) {
    struct NtArenaChunk *next = ch->next;
    free(ch);
    ch = next;
  }
  free(t->cstr); free(t->len); free(t->hash); free(t->traits); free(t->slots); free(t);
}

static const char *nt_intern_key(NodeTable *nt, const char *key, size_t klen) {
  SpSymId sid = nt_sym_intern(nt, key, klen);
  return nt->sym_cstr[sid];
}

static char *nt_val_alloc(NodeTable *nt, const char *val, size_t vlen, unsigned char *pooled) {
  int has_nul = vlen > 0 && memchr(val, '\0', vlen) != NULL;
  if (has_nul) nt->has_nul_str = 1;
  if (vlen <= 64 && !has_nul) {
    *pooled = 1;
    SpSymId sid = nt_sym_intern(nt, val, vlen);
    return (char *)nt->sym_cstr[sid];
  }
  *pooled = 0;
  return dup_n(val, vlen);
}

static void node_add_str(NodeTable *nt, SpNode *nd, const char *key, size_t klen, char *val /*owned*/, size_t vlen, unsigned char pooled) {
  if (klen == 4 && memcmp(key, "name", 4) == 0) {
    if (!nd->name_sym) {
      nd->name_sym = nt_sym_intern(nt, val, vlen);
    }
    if (!pooled) free(val);
    return;
  }
  ensure_cap_u16((void **)&nd->s, &nd->cs, (int)nd->ns + 1, sizeof(SpStrField));
  nd->s[nd->ns].key = nt_intern_key(nt, key, klen);
  nd->s[nd->ns].disc = SP_FIELD_DISC(key, klen);
  nd->s[nd->ns].pooled = pooled;
  nd->s[nd->ns].val = val;
  nd->s[nd->ns].val_len = vlen;
  nd->ns++;
}

static void node_add_int(NodeTable *nt, SpNode *nd, const char *key, size_t klen, long long v) {
  /* (a position, packed flag, or inline hot-int key's slot; a second put of
     it, as of any key, is not the one a read finds) */
  int ps = nt_pos_slot(key);
  if (ps >= 0) {
    if (!((nd->posmask >> ps) & 1)) { nd->pos[ps] = (int)v; nd->posmask |= (unsigned char)(1u << ps); }
    return;
  }
  int cs = nt_cflag_slot(key);
  if (cs >= 0) {
    unsigned short bit = (unsigned short)(1u << cs);
    if (!(nd->cmask & bit)) {
      nd->cmask |= bit;
      if (v) nd->cflags |= bit;
    }
    return;
  }
  if (klen == 4 && memcmp(key, "decl", 4) == 0 && v >= INT_MIN && v <= INT_MAX) {
    if (!(nd->himask & NT_HI_DECL)) {
      for (int j = 0; j < nd->ni; j++)
        if (sp_streq(nd->i[j].key, "decl")) return;
      nd->decl = (int)v; nd->himask |= NT_HI_DECL;
    }
    return;
  }
  if (klen == 5 && memcmp(key, "depth", 5) == 0 && v >= 0 && v <= 255) {
    if (!(nd->himask & NT_HI_DEPTH)) {
      for (int j = 0; j < nd->ni; j++)
        if (sp_streq(nd->i[j].key, "depth")) return;
      nd->depth = (unsigned char)v; nd->himask |= NT_HI_DEPTH;
    }
    return;
  }
  if (klen == 5 && memcmp(key, "value", 5) == 0) {
    if (nd->himask & NT_HI_VALUE) return;
    if (!(nd->himask & NT_HI_FLAGS)) { nd->hval = v; nd->himask |= NT_HI_VALUE; return; }
  }
  if (klen == 5 && memcmp(key, "flags", 5) == 0) {
    if (nd->himask & NT_HI_FLAGS) return;
    if (!(nd->himask & NT_HI_VALUE)) { nd->hval = v; nd->himask |= NT_HI_FLAGS; return; }
  }
  ensure_cap_u16((void **)&nd->i, &nd->ci, (int)nd->ni + 1, sizeof(SpIntField));
  nd->i[nd->ni].key = nt_intern_key(nt, key, klen);
  nd->i[nd->ni].disc = SP_FIELD_DISC(key, klen);
  nd->i[nd->ni].val = v;
  nd->ni++;
}

const char *const NT_HREF_KEYS[NT_HREF_COUNT] = {
  "receiver", "arguments", "block", "body", "statements", "value"
};
const char *const NT_HARR_KEYS[4] = { NULL, "body", "arguments", "elements" };

/* A ref view (nt_ref_view_push) into its node's slot, and out again */
static void view_put(NodeTable *nt, NtRefView *v) {
  if (v->id < 0 || v->id >= nt->count) return;
  SpNode *nd = &nt->nodes[v->id];
  unsigned char bit = (unsigned char)(1u << v->slot);
  v->had = (nd->rmask & bit) != 0;
  v->was = v->had ? nd->href[v->slot] : -1;
  if (!v->had) {   /* (a field the node has not: read as its last) */
    nd->hpos[v->slot] = (unsigned char)nt_node_ref_count(nd);
    nd->rmask |= bit;
  }
  nd->href[v->slot] = v->val;
}
static void view_take(NodeTable *nt, NtRefView *v) {
  if (v->id < 0 || v->id >= nt->count) return;
  SpNode *nd = &nt->nodes[v->id];
  if (v->had) nd->href[v->slot] = v->was;
  else nd->rmask &= (unsigned char)~(1u << v->slot);
}
/* The stored tree without the views, for what writes, copies or maps it; nt_views_on(nt, its answer) puts them back
   over what is stored by then */
static int nt_views_off(NodeTable *nt) {
  if (__builtin_expect(nt->ref_views_n == 0, 1) || nt->ref_views_off) return 0;
  for (int i = nt->ref_views_n - 1; i >= 0; i--) view_take(nt, &nt->ref_views[i]);
  return nt->ref_views_off = 1;
}
static void nt_views_on(NodeTable *nt, int off) {
  if (!off) return;
  nt->ref_views_off = 0;
  for (int i = 0; i < nt->ref_views_n; i++) view_put(nt, &nt->ref_views[i]);
}

static void node_add_ref(NodeTable *nt, SpNode *nd, const char *key, size_t klen, int ref) {
  int hs = nt_hot_ref_slot(key);
  if (hs >= 0) {
    if ((nd->rmask >> hs) & 1) return;
    int pos = nt_node_ref_count(nd);
    if (pos < 255) {
      nd->hpos[hs] = (unsigned char)pos;
      nd->href[hs] = ref;
      nd->rmask |= (unsigned char)(1u << hs);
      return;
    }
  }
  ensure_cap_u8((void **)&nd->r, &nd->cr, (int)nd->nr + 1, sizeof(SpRefField));
  nd->r[nd->nr].key = nt_intern_key(nt, key, klen);
  nd->r[nd->nr].disc = SP_FIELD_DISC(key, klen);
  nd->r[nd->nr].ref = ref;
  nd->nr++;
}

static int node_add_arr(NodeTable *nt, SpNode *nd, const char *key, size_t klen, int *ids, int n /*owned*/) {
  unsigned tag = nt_hot_arr_tag(key);
  if (tag && NT_HARR_TAG(nd) == NT_HARR_NONE) {
    nd->harr = ids;
    nd->harr_n = n;
    nd->himask = (unsigned char)((nd->himask & ~NT_HARR_MASK) | (tag << NT_HARR_SHIFT));
    return 0;
  }
  ensure_cap_u8((void **)&nd->a, &nd->ca, (int)nd->na + 1, sizeof(SpArrField));
  nd->a[nd->na].key = nt_intern_key(nt, key, klen);
  nd->a[nd->na].disc = SP_FIELD_DISC(key, klen);
  nd->a[nd->na].ids = ids;
  nd->a[nd->na].n = n;
  nd->na++;
  return (NT_HARR_TAG(nd) ? 1 : 0) + (int)nd->na - 1;
}

/* A node's entry in nt->aux (node_table.h), the array first extended to
   it: a new entry is unmarked, uncopied and of no origin. */
struct NtAux { unsigned mark, pass; int to, from, a, k; char how; };
static struct NtAux *nt_aux(NodeTable *nt, int id) {
  if (id >= nt->aux_cap) {
    int old = nt->aux_cap;
    SP_VEC_ENSURE(nt->aux, nt->aux_cap, id + 1, 1024);
    for (int i = old; i < nt->aux_cap; i++) nt->aux[i] = (struct NtAux){ 0, 0, -1, -1, 0, 0, 0 };
  }
  return &nt->aux[id];
}
/* ids [lo, hi) taken anew (a rewrite can drop the nodes it appended and
   append others in their place) */
static void nt_aux_reset(NodeTable *nt, int lo, int hi) {
  for (int i = lo; i < hi && i < nt->aux_cap; i++) nt->aux[i] = (struct NtAux){ 0, 0, -1, -1, 0, 0, 0 };
}

/* The pass appending now, as its origins carry it: a hash of its name,
   0 for none */
static unsigned nt_pass_hash(const NodeTable *nt) {
  if (!nt->pass) return 0;
  unsigned h = sp_strhash(nt->pass);
  return h ? h : 1;
}
/* One origin's count, in nt->counts: how many nodes the pass has given
   (from, how, a) so far. */
struct NtCount { unsigned pass; int from, a, n; char how; };
static unsigned nt_count_slot(const struct NtCount *e, int cap, unsigned pass, int from, char how, int a) {
  unsigned i = (pass ^ (unsigned)from * 2654435761u ^ (unsigned)a * 40503u ^ (unsigned char)how) & (unsigned)(cap - 1);
  while (e[i].n && !(e[i].pass == pass && e[i].from == from && e[i].how == how && e[i].a == a))
    i = (i + 1) & (unsigned)(cap - 1);
  return i;
}
/* the k of the next node the pass (its hash) gives (from, how, a):
   counted in that pass's own walk, so another pass that runs before or
   after it does not move it */
static int nt_count_next(NodeTable *nt, unsigned pass, int from, char how, int a) {
  if (2 * (nt->ncounts + 1) > nt->counts_cap) {
    if (nt->counts_cap > INT_MAX / 2) nt_oom();
    int cap = nt->counts_cap ? nt->counts_cap * 2 : 256;
    struct NtCount *g = sp_xcalloc((size_t)cap, sizeof *g);
    for (int i = 0; i < nt->counts_cap; i++)
      if (nt->counts[i].n) {
        const struct NtCount *o = &nt->counts[i];
        g[nt_count_slot(g, cap, o->pass, o->from, o->how, o->a)] = *o;
      }
    free(nt->counts);
    nt->counts = g; nt->counts_cap = cap;
  }
  struct NtCount *e = &nt->counts[nt_count_slot(nt->counts, nt->counts_cap, pass, from, how, a)];
  if (!e->n) { *e = (struct NtCount){ pass, from, a, 0, how }; nt->ncounts++; }
  return ++e->n;
}
/* `node` given its origin: its source (how 'c'), or the node it is first
   linked under (how 'r': ref field a; 'a': array field a), by the pass
   appending now, as that pass's k-th such node */
static void nt_set_origin(NodeTable *nt, int node, int from, char how, int a) {
  struct NtAux *x = nt_aux(nt, node);
  x->from = from; x->how = how; x->a = a;
  x->pass = nt_pass_hash(nt);
  x->k = nt_count_next(nt, x->pass, from, how, a);
}
void nt_origin_set(NodeTable *nt, int node, int from, char how, int a) {
  if (nt->orig_lo && node >= nt->orig_lo) nt_set_origin(nt, node, from, how, a);
}
/* `child` linked under `parent`: the first link of a node appended since
   nt_track_origins is where it came from */
static void nt_place(NodeTable *nt, int parent, int child, char how, int a) {
  if (!nt->orig_lo || child < nt->orig_lo || child >= nt->count) return;
  if (!nt_aux(nt, child)->how) nt_set_origin(nt, child, parent, how, a);
}

/* ---- the parent map kept across edits (nt_parents) ---- */

/* the map a caller may still read, freed at the next ask */
static void par_retire(NodeTable *nt, int *p) {
  SP_VEC_ENSURE(nt->par_old, nt->cpar_old, nt->npar_old + 1, 4);
  nt->par_old[nt->npar_old++] = p;
}
static void par_drop(NodeTable *nt) {
  if (nt->par) par_retire(nt, nt->par);
  free(nt->par_nref); free(nt->par_prev);
  nt->par = nt->par_nref = nt->par_prev = NULL; nt->par_cap = 0; nt->par_ahead = 0;
}
/* the map covers the nodes below count: a new node is a root no slot holds yet */
static void par_cover(NodeTable *nt) {
  if (!nt->par) return;
  /* (a slot named this node before it was made: the rebuild counts it now) */
  if (nt->par_ahead && nt->count > nt->par_ahead) { par_drop(nt); return; }
  if (nt->count <= nt->par_cap) return;
  int cap = nt->par_cap * 2 > nt->count ? nt->par_cap * 2 : nt->count;
  int *p = sp_xmalloc(sizeof(int) * ((size_t)cap + 1));
  int *r = sp_xmalloc(sizeof(int) * ((size_t)cap + 1));
  int *q = sp_xmalloc(sizeof(int) * ((size_t)cap + 1));
  memcpy(p, nt->par, sizeof(int) * (size_t)nt->par_cap);
  memcpy(r, nt->par_nref, sizeof(int) * (size_t)nt->par_cap);
  memcpy(q, nt->par_prev, sizeof(int) * (size_t)nt->par_cap);
  for (int i = nt->par_cap; i <= cap; i++) { p[i] = -1; r[i] = 0; q[i] = -1; }
  /* (not realloc: a caller may still read the map it borrowed before the growth) */
  par_retire(nt, nt->par);
  free(nt->par_nref); free(nt->par_prev);
  nt->par = p; nt->par_nref = r; nt->par_prev = q; nt->par_cap = cap;
}
static void nt_elab_touch(NodeTable *nt, int id);
static void par_link(NodeTable *nt, int parent, int child) {
  if (!nt->par || child < 0) return;
  if (child >= nt->count) { if (!nt->par_ahead || child < nt->par_ahead) nt->par_ahead = child; return; }
  nt->par_nref[child]++;
  if (nt->par[child] < parent) { nt->par_prev[child] = nt->par[child]; nt->par[child] = parent; }
}
static int par_holds(const SpNode *nd, int child) {
  if (nd->rmask)
    for (int k = 0; k < NT_HREF_COUNT; k++) if (((nd->rmask >> k) & 1) && nd->href[k] == child) return 1;
  for (int j = 0; j < nd->nr; j++) if (nd->r[j].ref == child) return 1;
  if (NT_HARR_TAG(nd)) for (int e = 0; e < nd->harr_n; e++) if (nd->harr[e] == child) return 1;
  for (int j = 0; j < nd->na; j++) for (int e = 0; e < nd->a[j].n; e++) if (nd->a[j].ids[e] == child) return 1;
  return 0;
}
/* parent's slot no longer holds child; called after the slot is written */
static void par_unlink(NodeTable *nt, int parent, int child) {
  if (!nt->par || child < 0 || child >= nt->count) return;
  if (--nt->par_nref[child] <= 0) { nt->par_nref[child] = 0; nt->par[child] = nt->par_prev[child] = -1; return; }
  /* (the one slot left is the holder par[child] replaced, when that still holds it: a copy of a node that takes
     children of its own, made by replacing the ones it shared, hands each back without a rebuild) */
  if (nt->par[child] == parent && nt->par_nref[child] == 1 && !par_holds(&nt->nodes[parent], child)) {
    int q = nt->par_prev[child];
    if (q >= 0 && q < nt->count && q != parent && par_holds(&nt->nodes[q], child)) {
      nt->par[child] = q; nt->par_prev[child] = -1;
      return;
    }
  }
  /* (another node holds it too, and which is the highest is not kept: the rebuild finds it) */
  if (nt->par[child] == parent && !par_holds(&nt->nodes[parent], child)) par_drop(nt);
}
static void par_node(NodeTable *nt, int id) {
  const SpNode *nd = &nt->nodes[id];
  if (nd->rmask)
    for (int k = 0; k < NT_HREF_COUNT; k++) if ((nd->rmask >> k) & 1) par_link(nt, id, nd->href[k]);
  for (int j = 0; j < nd->nr; j++) par_link(nt, id, nd->r[j].ref);
  if (NT_HARR_TAG(nd)) for (int e = 0; e < nd->harr_n; e++) par_link(nt, id, nd->harr[e]);
  for (int j = 0; j < nd->na; j++) for (int e = 0; e < nd->a[j].n; e++) par_link(nt, id, nd->a[j].ids[e]);
}

static const int *parents_build_stored(NodeTable *nt) {
  if (nt->par) {
    par_cover(nt);
    if (nt->par) return nt->par;
  }
  int cap = nt->count;
  nt->par = sp_xmalloc(sizeof(int) * ((size_t)cap + 1));
  nt->par_nref = sp_xmalloc(sizeof(int) * ((size_t)cap + 1));
  nt->par_prev = sp_xmalloc(sizeof(int) * ((size_t)cap + 1));
  nt->par_cap = cap;
  for (int i = 0; i <= cap; i++) { nt->par[i] = -1; nt->par_nref[i] = 0; nt->par_prev[i] = -1; }
  for (int id = 0; id < nt->count; id++) {
    NT_WORK();   /* (a rebuilt map is a walk of the table, which the scale test counts) */
    par_node(nt, id);
  }
  return nt->par;
}
static const int *nt_parents_build(NodeTable *nt) {
  int off = nt_views_off(nt);
  const int *r = parents_build_stored(nt);
  nt_views_on(nt, off);
  return r;
}

const int *nt_parents(NodeTable *nt) {
  if (nt->par_live == 0) {
    for (int i = 0; i < nt->npar_old; i++) free(nt->par_old[i]);
    nt->npar_old = 0;
  }
  return nt_parents_build(nt);
}

const int *nt_parents_pin(const NodeTable *nt) {
  NodeTable *w = (NodeTable *)nt;
  w->par_live++;
  return nt_parents_build(w);
}

void nt_parents_unpin(const NodeTable *nt) {
  if (!nt) return;
  NodeTable *w = (NodeTable *)nt;
  if (w->par_live > 0) w->par_live--;
}

int *nt_parents_copy(const NodeTable *nt) {
  int *parent = sp_xmalloc(sizeof(int) * ((size_t)nt->count + 1));
  const int *par = nt_parents_build((NodeTable *)nt);
  if (nt->count > 0) memcpy(parent, par, sizeof(int) * (size_t)nt->count);
  return parent;
}

/* id's list `was` is `now` (already written): a list rewritten mostly keeps
   its entries, so only the ones it gained or lost move */
static void par_relist(NodeTable *nt, int id, const int *was, int wn, const int *now, int n) {
  /* Track added/removed elements and cross-mark adoptions for the load record,
     whether or not a parent map is currently cached. */
  if (nt->elab_mark > 0 && (wn || n)) {
    if (wn == 0) {
      for (int e = 0; e < n; e++) nt_elab_touch(nt, now[e]);
    } else if (n == 0) {
      for (int e = 0; e < wn; e++) nt_elab_touch(nt, was[e]);
    } else if ((uint64_t)wn * (uint64_t)n <= 256) {
      for (int e = 0; e < wn; e++) {
        int found = 0;
        for (int f = 0; f < n; f++) if (now[f] == was[e]) { found = 1; break; }
        if (!found) nt_elab_touch(nt, was[e]);
      }
      for (int e = 0; e < n; e++) {
        int found = 0;
        for (int f = 0; f < wn; f++) if (was[f] == now[e]) { found = 1; break; }
        if (!found || (id >= nt->elab_mark && now[e] >= 0 && now[e] < nt->elab_mark)) nt_elab_touch(nt, now[e]);
      }
    } else {
      nt->elab_ver++;
      nt->elab_touched = 1;
    }
  }
  if (!nt->par || (!wn && !n)) return;
  if (wn == 0) {
    for (int j = 0; j < n && nt->par; j++) par_link(nt, id, now[j]);
    return;
  }
  if (n == 0 && wn == 1) {
    par_unlink(nt, id, was[0]);
    return;
  }
  int sbuf[64];
  size_t need = (size_t)wn + (size_t)n;
  int *o = need <= sizeof sbuf / sizeof sbuf[0] ? sbuf : sp_xmalloc(sizeof(int) * (need + 1));
  int *w = o + wn;
  if (wn) memcpy(o, was, sizeof(int) * (size_t)wn);
  if (n) memcpy(w, now, sizeof(int) * (size_t)n);
  if (wn > 1) qsort(o, (size_t)wn, sizeof(int), sp_int_cmp);
  if (n > 1) qsort(w, (size_t)n, sizeof(int), sp_int_cmp);
  int i = 0, j = 0, nlost = 0;
  while (i < wn || j < n) {
    int v = i < wn && (j >= n || o[i] <= w[j]) ? o[i] : w[j], a = 0, b = 0;
    while (i < wn && o[i] == v) { i++; a++; }
    while (j < n && w[j] == v) { j++; b++; }
    for (; b > a; b--) par_link(nt, id, v);
    /* (one the list still holds keeps id as a parent; one it lost is kept in o's front, asked once the counts are settled) */
    if (a > b && v >= 0 && v < nt->count) {
      if (b) nt->par_nref[v] -= a - b;
      else { nt->par_nref[v] -= a - 1; o[nlost++] = v; }
    }
    if (!nt->par) break;
  }
  for (int k = 0; k < nlost && nt->par; k++) par_unlink(nt, id, o[k]);
  if (o != sbuf) free(o);
}

static inline int nt_is_lvw_kind(NodeKind k) {
  return k == NK_LocalVariableWriteNode || k == NK_LocalVariableTargetNode ||
         k == NK_LocalVariableOrWriteNode || k == NK_LocalVariableAndWriteNode ||
         k == NK_LocalVariableOperatorWriteNode;
}
static inline void nt_lvw_touch(NodeTable *nt, int id) {
  nt->lvw_ver++;
  if (id < nt->lvw_edit_mark) nt->lvw_edit_ver++;
  if (id < nt->lvw_mark) nt->lvw_low_ver++;
}

static inline int nt_is_const_write_or_hdr_kind(NodeKind k) {
  return k == NK_ConstantWriteNode || k == NK_ConstantOrWriteNode ||
         k == NK_ConstantAndWriteNode || k == NK_ConstantOperatorWriteNode ||
         k == NK_ConstantTargetNode || k == NK_ConstantPathWriteNode ||
         k == NK_ConstantPathOrWriteNode || k == NK_ConstantPathAndWriteNode ||
         k == NK_ConstantPathOperatorWriteNode || k == NK_ConstantPathTargetNode ||
         k == NK_ClassNode || k == NK_ModuleNode;
}

static inline int nt_is_const_ref_or_hdr_kind(NodeKind k) {
  return nt_is_const_write_or_hdr_kind(k) ||
         k == NK_ConstantReadNode || k == NK_ConstantPathNode;
}

static void nki_drop(NodeTable *nt);

static void nt_pass_flags_ensure(NodeTable *nt, int need) {
  if (need <= nt->pass_flags_cap) return;
  int old = nt->pass_flags_cap;
  SP_VEC_ENSURE(nt->pass_flags, nt->pass_flags_cap, need, nt->node_cap > 256 ? nt->node_cap : 256);
  memset(nt->pass_flags + old, 0, sizeof *nt->pass_flags * (size_t)(nt->pass_flags_cap - old));
}

void nt_pass_flag_set(NodeTable *nt, int id, uint64_t flag) {
  if (id < 0 || id >= nt->count) return;
  nt_pass_flags_ensure(nt, id + 1);
  if ((nt->pass_flags[id] & flag) != flag) {
    if ((flag & NT_PF_BUILTIN_ONLY) && !(nt->pass_flags[id] & NT_PF_BUILTIN_ONLY))
      nt->builtin_marks++;
    nt->pass_flags[id] |= flag;
    nt->edits++; nt->int_edits++; nt_note_edited(nt, id);
    if (flag & NT_PF_PRIVATE_HELPER) nt_elab_touch(nt, id);
  }
}

void nt_pass_flag_clear(NodeTable *nt, int id, uint64_t flag) {
  if (id < 0 || id >= nt->count) return;
  if (nt->pass_flags && id < nt->pass_flags_cap && (nt->pass_flags[id] & flag)) {
    if ((flag & NT_PF_BUILTIN_ONLY) && (nt->pass_flags[id] & NT_PF_BUILTIN_ONLY) && nt->builtin_marks > 0)
      nt->builtin_marks--;
    nt->pass_flags[id] &= ~flag;
    nt->edits++; nt->int_edits++; nt_note_edited(nt, id);
    if (flag & NT_PF_PRIVATE_HELPER) nt_elab_touch(nt, id);
  }
}

void nt_pass_flags_copy(NodeTable *nt, int dst, int src) {
  if (!nt->pass_flags || src < 0 || src >= nt->pass_flags_cap || !nt->pass_flags[src]) return;
  nt_pass_flag_set(nt, dst, nt->pass_flags[src]);
}

static void nt_const_id_ensure(NodeTable *nt, int need) {
  if (need <= nt->const_id_cap) return;
  int old = nt->const_id_cap;
  SP_VEC_ENSURE(nt->const_id, nt->const_id_cap, need, nt->node_cap > 256 ? nt->node_cap : 256);
  memset(nt->const_id + old, 0, sizeof(int) * (size_t)(nt->const_id_cap - old));
}

void nt_const_id_set(NodeTable *nt, int id, int cid) {
  if (!nt || id < 0 || id >= nt->count) return;
  if (cid < 0) {
    if (nt->const_id && id < nt->const_id_cap) nt->const_id[id] = 0;
    return;
  }
  nt_const_id_ensure(nt, id + 1);
  nt->const_id[id] = cid + 1;
}

void nt_const_id_clear(NodeTable *nt) {
  if (!nt) return;
  nt->const_id_gen++;
  if (nt->const_id && nt->const_id_cap > 0)
    memset(nt->const_id, 0, sizeof(int) * (size_t)nt->const_id_cap);
}

void nt_note_dropped_target(NodeTable *nt, int target) {
  if (!nt || target < 0) return;
  SP_VEC_ENSURE(nt->dropped_targets, nt->cdropped_targets, nt->ndropped_targets + 1, 8);
  nt->dropped_targets[nt->ndropped_targets++] = target;
  nt->const_ver++;
}

static void nt_free_node_fields(NodeTable *nt, SpNode *nd) {
  for (int j = 0; j < nd->ns; j++)
    if (!nd->s[j].pooled) {
      if (nt) nt_retire(nt, nd->s[j].val);
      else free(nd->s[j].val);
    }
  free(nd->harr);
  for (int j = 0; j < nd->na; j++) free(nd->a[j].ids);
  free(nd->s); free(nd->i); free(nd->r); free(nd->a);
}

void nt_truncate(NodeTable *nt, int count) {
  if (count < 0 || count >= nt->count) return;
  nt->elab_ver++;
  if (count < nt->elab_mark) nt->elab_touched = 1;
  else if (count < nt->elab_low_edit) nt->elab_low_edit = count;
  for (int i = count; i < nt->count; i++) nt_free_node_fields(nt, &nt->nodes[i]);
  memset(&nt->nodes[count], 0, sizeof(SpNode) * (size_t)(nt->count - count));
  nt_aux_reset(nt, count, nt->count);
  if (nt->split_at && count < nt->nsplit_at) {
    int hi = nt->count < nt->nsplit_at ? nt->count : nt->nsplit_at;
    if (hi > count) memset(nt->split_at + count, 0, sizeof(int) * (size_t)(hi - count));
  }
  nt->watch_over = 1;
  nt->edited_over = 1;
  if (nt->ndropped_targets) {
    int w = 0;
    for (int i = 0; i < nt->ndropped_targets; i++)
      if (nt->dropped_targets[i] < count) nt->dropped_targets[w++] = nt->dropped_targets[i];
    nt->ndropped_targets = w;
  }
  if (nt->nload_cands) {
    int w = 0;
    for (int i = 0; i < nt->nload_cands; i++) {
      if (nt->load_cands[i].node < count) nt->load_cands[w++] = nt->load_cands[i];
      else free(nt->load_cands[i].files);
    }
    nt->nload_cands = w;
  }
  if (nt->pass_flags && count < nt->pass_flags_cap) {
    int hi = nt->count < nt->pass_flags_cap ? nt->count : nt->pass_flags_cap;
    if (hi > count) {
      for (int i = count; i < hi; i++)
        if ((nt->pass_flags[i] & NT_PF_BUILTIN_ONLY) && nt->builtin_marks > 0) nt->builtin_marks--;
      memset(nt->pass_flags + count, 0, sizeof *nt->pass_flags * (size_t)(hi - count));
    }
  }
  if (nt->const_id && count < nt->const_id_cap) {
    int hi = nt->count < nt->const_id_cap ? nt->count : nt->const_id_cap;
    if (hi > count) memset(nt->const_id + count, 0, sizeof(int) * (size_t)(hi - count));
  }
  /* (the dropped nodes' slots counted toward the nodes they held) */
  par_drop(nt);
  if (count < nt->low_mark) nt->low_edited_id = NT_LOW_REBUILD;
  if (count < nt->sof_mark) nt->sof_touched = 1;
  if (count < nt->mdx_mark) nt->mdx_touched = 1;
  if (count < nt->feat_mark) nt->feat_touched = 1;
  nt->version++; nt->edits++;
  nt->kind_retype_ver++;
  nt->lvw_ver++; nt->lvw_low_ver++; nt->lvw_edit_ver++;
  nt->const_ver++;
  nt->lit_str_ver++;
  nt->par_ver++;
  if (nt->cref_mark > count) nt->cref_mark = count;
  nki_drop(nt);
  nt->count = count;
}

static inline void nt_par_touch_edge(NodeTable *nt, int parent, int child) {
  if (parent < nt->cref_mark || (child >= 0 && child < nt->cref_mark)) nt->par_ver++;
}
static inline void nt_par_touch_arr(NodeTable *nt, int id, const int *ids, int n) {
  if (id < nt->cref_mark) { nt->par_ver++; return; }
  for (int e = 0; e < n; e++)
    if (ids[e] >= 0 && ids[e] < nt->cref_mark) { nt->par_ver++; return; }
}

void nt_parents_moved(NodeTable *nt, int parent, int old, int with) {
  if (old == with) return;
  nt_elab_touch(nt, parent);
  if (old >= 0) nt_elab_touch(nt, old);
  if (with >= 0) nt_elab_touch(nt, with);
  if (parent < nt->cref_mark || (old >= 0 && old < nt->cref_mark) ||
      (with >= 0 && with < nt->cref_mark)) nt->par_ver++;
  par_link(nt, parent, with);
  par_unlink(nt, parent, old);
}

void nt_track_origins(NodeTable *nt) { nt->orig_lo = nt->count > 0 ? nt->count : 1; }

const char *nt_set_pass(NodeTable *nt, const char *pass) {
  const char *was = nt->pass;
  nt->pass = pass;
  return was;
}

int nt_origin(const NodeTable *nt, int id, char *how, int *a, unsigned *pass, int *k) {
  if (!nt->orig_lo || id < nt->orig_lo || id >= nt->aux_cap || !nt->aux[id].how) return -1;
  const struct NtAux *x = &nt->aux[id];
  *how = x->how; *a = x->a; *pass = x->pass; *k = x->k;
  return x->from;
}

int nt_clone_source(const NodeTable *nt, int id) {
  char how = 0; int a = 0, k = 0; unsigned pass = 0;
  int from = nt_origin(nt, id, &how, &a, &pass, &k);
  return how == 'c' ? from : -1;
}

/* ---- filling the table (the parser's walk) ---- */

/* See node_table.h. A held name of a long one: its first bytes, cut at a character's start, then "_h" and 12 hex
   digits of its FNV-1a hash; every one made is kept, the written text beside it, and a second text that comes to
   the same held name stops the compile. */
/* The slot of bound_slots `held` has, or the free one it would take (a slot is an entry's index + 1, 0 = free) */
static size_t nt_bound_slot(const NodeTable *nt, const char *held) {
  size_t mask = nt->bound_cap * 2 - 1;
  size_t at = (size_t)sp_strnhash(held, (unsigned)strlen(held)) & mask;
  while (nt->bound_slots[at] && strcmp(nt->bound_names[nt->bound_slots[at] - 1].held, held) != 0) at = (at + 1) & mask;
  return at;
}
static const char *nt_bound_register(NodeTable *nt, const char *held, const char *written, size_t len) {
  if (nt->bound_n == nt->bound_cap) {
    nt->bound_cap = nt->bound_cap ? nt->bound_cap * 2 : 16;
    nt->bound_names = sp_xrealloc(nt->bound_names, nt->bound_cap * sizeof *nt->bound_names);
    free(nt->bound_slots);
    nt->bound_slots = sp_xcalloc(nt->bound_cap * 2, sizeof *nt->bound_slots);
    for (size_t i = 0; i < nt->bound_n; i++) nt->bound_slots[nt_bound_slot(nt, nt->bound_names[i].held)] = i + 1;
  }
  size_t at = nt_bound_slot(nt, held);
  if (nt->bound_slots[at]) {
    const NtBoundName *b = &nt->bound_names[nt->bound_slots[at] - 1];
    if (strlen(b->written) != len || memcmp(b->written, written, len) != 0) {
      fprintf(stderr, "spinel: internal error: the names `%.*s` and `%s` are both held as `%s`\n",
              (int)len, written, b->written, held);
      exit(1);
    }
    return b->held;
  }
  char *w = sp_xmalloc(len + 1);
  memcpy(w, written, len); w[len] = '\0';
  nt->bound_names[nt->bound_n].held = sp_xstrdup(held);
  nt->bound_names[nt->bound_n].written = w;
  nt->bound_slots[at] = ++nt->bound_n;
  return nt->bound_names[nt->bound_n - 1].held;
}
const char *nt_name_bounded(NodeTable *nt, const char *s, size_t len, size_t *olen) {
  if (!nt || len <= NT_NAME_BOUND) { if (olen) *olen = len; return NULL; }
  unsigned long long h = 1469598103934665603ULL;
  for (size_t i = 0; i < len; i++) { h ^= (unsigned char)s[i]; h *= 1099511628211ULL; }
  size_t keep = NT_NAME_BOUND - 16;
  while (keep > 0 && ((unsigned char)s[keep] & 0xC0) == 0x80) keep--;
  char buf[NT_NAME_BOUND + 1];
  memcpy(buf, s, keep);
  snprintf(buf + keep, sizeof buf - keep, "_h%012llx", h & 0xFFFFFFFFFFFFULL);
  const char *held = nt_bound_register(nt, buf, s, len);
  if (olen) *olen = strlen(held);
  return held;
}
const char *nt_name_written(const NodeTable *nt, const char *held) {
  if (!nt || !held || !nt->bound_n) return held;
  size_t e = nt->bound_slots[nt_bound_slot(nt, held)];
  return e ? nt->bound_names[e - 1].written : held;
}

NodeTable *nt_new_table(void) {
  NodeTable *nt = sp_xcalloc(1, sizeof(NodeTable));
  nt->low_edited_id = NT_LOW_UNCHANGED;
  return nt;
}

/* An edit of the type or a string field of node id: noted when the node is
   below the mark an index was built to (low_mark). */
static void nt_low_touch(NodeTable *nt, int id) {
  if (id < nt->low_mark && nt->low_edited_id != id && nt->low_edited_id != NT_LOW_REBUILD) {
    if (nt->nlow_ids < NT_LOW_MAX) {
      if (!nt->low_ids) nt->low_ids = (int *)sp_xmalloc(sizeof(int) * NT_LOW_MAX);
      nt->low_ids[nt->nlow_ids++] = nt->low_edited_id = id;
    } else nt->low_edited_id = NT_LOW_REBUILD;
  }
}
void nt_low_watch(NodeTable *nt) {
  nt->low_mark = nt->count;
  nt->low_edited_id = NT_LOW_UNCHANGED;
  nt->nlow_ids = 0;
}
/* (a node the index of defined names reads, nt_mdx_watch) */
static inline int nt_mdx_kind(NodeKind k) {
  return k == NK_CallNode || k == NK_DefNode || k == NK_AliasMethodNode || k == NK_UndefNode || k == NK_ArgumentsNode ||
         k == NK_ArrayNode || k == NK_SymbolNode || k == NK_StringNode;
}
static inline void nt_mdx_touch(NodeTable *nt, int id) {
  if (id >= 0 && id < nt->mdx_mark && id < nt->count && nt_mdx_kind((NodeKind)nt->nodes[id].kind)) nt->mdx_touched = 1;
}
static inline int nt_feat_kind(NodeKind k) {
  return k == NK_CallNode || k == NK_ArgumentsNode || k == NK_ArrayNode || k == NK_SplatNode || k == NK_AliasMethodNode ||
         k == NK_SymbolNode || k == NK_StringNode || k == NK_InterpolatedSymbolNode || k == NK_InterpolatedStringNode ||
         k == NK_ClassNode || k == NK_ModuleNode || k == NK_ConstantWriteNode || k == NK_ConstantPathNode || k == NK_ConstantReadNode ||
         k == NK_InstanceVariableReadNode || k == NK_InstanceVariableWriteNode || k == NK_InstanceVariableOrWriteNode ||
         k == NK_InstanceVariableAndWriteNode || k == NK_InstanceVariableOperatorWriteNode || k == NK_InstanceVariableTargetNode;
}
static inline void nt_feat_touch(NodeTable *nt, int id) {
  if (id >= 0 && id < nt->feat_mark && id < nt->count && nt_feat_kind((NodeKind)nt->nodes[id].kind)) nt->feat_touched = 1;
}
static void nt_sof_touch(NodeTable *nt, int id) {
  if (id >= 0 && id < nt->mdx_mark) nt->mdx_touched = 1;
  if (id >= 0 && id < nt->feat_mark) nt->feat_touched = 1;
  if (id >= 0 && id < nt->sof_mark) nt->sof_touched = 1;
}
static void nt_sof_touch_str(NodeTable *nt, int id, const char *key) {
  nt_mdx_touch(nt, id);
  if (!nt_key_eq(key, "feat_ck") && !nt_key_eq(key, "feat_ck_hosts")) nt_feat_touch(nt, id);
  if (id < 0 || id >= nt->sof_mark || id >= nt->count) return;
  NodeKind k = (NodeKind)nt->nodes[id].kind;
  if (k == NK_CallNode) {
    if (nt_is_name_key(key)) nt->sof_touched = 1;
  } else if ((k == NK_SymbolNode && nt_key_eq(key, "value")) ||
             (k == NK_StringNode && nt_key_eq(key, "content"))) {
    if (nt->nsof_lit < NT_SOF_LIT_MAX) {
      if (!nt->sof_lit) nt->sof_lit = (int *)sp_xmalloc(sizeof(int) * NT_SOF_LIT_MAX);
      nt->sof_lit[nt->nsof_lit++] = id;
    } else nt->sof_touched = 1;
  }
}
/* a CallNode below sof_mark renamed from `from` to `to`: noted for
   SelfOnlyFacts, which reads a call's name only through a few predicates
   (sof_ren); one past what the note holds touches the table */
static void nt_sof_touch_rename(NodeTable *nt, int id, SpSymId from, SpSymId to) {
  if (from != to) {
    nt_mdx_touch(nt, id);
    if (id >= 0 && id < nt->feat_mark) nt->feat_touched = 1;
  }
  if (id < 0 || id >= nt->sof_mark || id >= nt->count || from == to) return;
  if ((NodeKind)nt->nodes[id].kind != NK_CallNode) return;
  /* (a pair noted already says nothing new: a re-entry renames its call and puts it back each time) */
  for (int i = 0; i < nt->nsof_ren; i++)
    if (nt->sof_ren[i].from == from && nt->sof_ren[i].to == to) return;
  if (nt->nsof_ren < NT_SOF_REN_MAX) {
    if (!nt->sof_ren) nt->sof_ren = (NtSofRen *)sp_xmalloc(sizeof(NtSofRen) * NT_SOF_REN_MAX);
    nt->sof_ren[nt->nsof_ren].from = from; nt->sof_ren[nt->nsof_ren].to = to; nt->nsof_ren++;
  } else nt->sof_touched = 1;
}
static void nt_sof_touch_ref(NodeTable *nt, int id, int child) {
  nt_mdx_touch(nt, id);
  nt_feat_touch(nt, id);
  if (id < 0 || id >= nt->sof_mark || id >= nt->count) return;
  NodeKind k = (NodeKind)nt->nodes[id].kind;
  if (k == NK_CallNode || k == NK_AliasMethodNode || k == NK_ArgumentsNode || k == NK_DefNode ||
      (child >= 0 && child < nt->count && nt_is_super_kind((NodeKind)nt->nodes[child].kind)))
    nt->sof_touched = 1;
}
void nt_mdx_watch(NodeTable *nt) {
  nt->mdx_mark = nt->count;
  nt->mdx_touched = 0;
}
void nt_feat_watch(NodeTable *nt, int mark) {
  nt->feat_mark = mark;
  nt->feat_touched = 0;
}
void nt_sof_watch(NodeTable *nt) {
  nt->sof_mark = nt->count;
  nt->sof_touched = 0;
  nt->nsof_lit = 0;
  nt->nsof_ren = 0;
}
void nt_elab_watch(NodeTable *nt) {
  nt->elab_mark = nt->count;
  nt->elab_low_edit = INT_MAX;
  nt->elab_touched = 0;
  nt->nelab_ids = 0;
}
void nt_elab_ext_watch(NodeTable *nt) {
  nt->elab_low_edit = INT_MAX;
}
/* An edit affecting the load-record point map (structure, kind, or an
   elab-read int/string field). Records ids < elab_mark in a bounded log
   so LR_BODY-local edits can extend incrementally; overflows to full walk. */
static void nt_elab_touch(NodeTable *nt, int id) {
  if (id < 0) return;
  nt->elab_ver++;
  if (id < nt->elab_mark) {
    if (!nt->elab_touched) {
      if (nt->nelab_ids && nt->elab_ids[nt->nelab_ids - 1] == id) return;
      if (nt->nelab_ids < NT_ELAB_MAX) {
        if (!nt->elab_ids) nt->elab_ids = (int *)sp_xmalloc(sizeof(int) * NT_ELAB_MAX);
        nt->elab_ids[nt->nelab_ids++] = id;
      } else nt->elab_touched = 1;
    }
  }
  else if (id < nt->elab_low_edit) nt->elab_low_edit = id;
}

/* String keys whose values are read by elab_points_walk / elab_child and
   their helpers. Non-elab metadata writes (e.g. const_cref, written_name,
   nil_name, feat_ck, synth, LocalVariableReadNode.name) do not invalidate
   the load-record point map. */
static int nt_str_key_affects_elab(NodeKind k, const char *key, size_t klen) {
  switch (klen) {
    case 3: return k == NK_LoadNode && memcmp(key, "how", 3) == 0;
    case 4:
      return memcmp(key, "name", 4) == 0 &&
             (k == NK_CallNode || k == NK_ConstantReadNode || k == NK_ConstantPathNode ||
              k == NK_ClassNode || k == NK_ModuleNode || k == NK_ConstantWriteNode ||
              k == NK_GlobalVariableWriteNode);
    case 5: return k == NK_SymbolNode && memcmp(key, "value", 5) == 0;
    case 6: return k == NK_LoadNode && memcmp(key, "method", 6) == 0;
    case 7:
      return (k == NK_StringNode && memcmp(key, "content", 7) == 0) ||
             memcmp(key, "qc_name", 7) == 0;
    case 9: return k == NK_StringNode && memcmp(key, "unescaped", 9) == 0;
    default: return 0;
  }
}

/* The node at `id`, the table first extended to it; the slots it grows by
   start empty. */
static SpNode *node_put(NodeTable *nt, int id) {
  if (id < 0) return NULL;
  nt_low_touch(nt, id);
  nt_elab_touch(nt, id);
  nt_sof_touch(nt, id);
  SP_VEC_ENSURE(nt->nodes, nt->node_cap, id + 1, 256);
  if (id >= nt->count) {
    memset(nt->nodes + nt->count, 0, sizeof(SpNode) * (size_t)(id + 1 - nt->count));
    nt_aux_reset(nt, nt->count, id + 1);
    nt->count = id + 1;
    par_cover(nt);
  }
  return &nt->nodes[id];
}

void nt_put_kind(NodeTable *nt, int id, NodeKind kind) {
  SpNode *nd = node_put(nt, id);
  if (nd) {
    if (nt_is_lit_str_kind((NodeKind)nd->kind) || nt_is_lit_str_kind(kind)) nt->lit_str_ver++;
    nd->kind = (unsigned char)kind;
  }
}
void nt_put_pm_flags(NodeTable *nt, int id, unsigned flags) {
  SpNode *nd = node_put(nt, id);
  if (nd) nd->pm_flags = (unsigned char)(NT_PMF_VALID | (flags & 0x7cu));
}
/* Invalidate cached Prism flags on up to `depth` ancestors of `id`, or set
   `stale_bit` on the table when the parent map is not live or `id` is shared. */
static void pm_flags_clear_up(NodeTable *nt, int id, int depth, unsigned char stale_bit) {
  if (nt->par && id >= 0 && id < nt->count && nt->par_nref[id] <= 1) {
    int p = nt->par[id];
    if (p >= 0 && p < nt->count) {
      nt->nodes[p].pm_flags = 0;
      if (depth > 1) {
        if (nt->par_nref[p] > 1) { nt->pm_flags_stale |= stale_bit; return; }
        int gp = nt->par[p];
        if (gp >= 0 && gp < nt->count) nt->nodes[gp].pm_flags = 0;
      }
    }
    return;
  }
  nt->pm_flags_stale |= stale_bit;
}
static void pm_flags_on_retype(NodeTable *nt, int id, NodeKind was, NodeKind now) {
  if (was == now) return;
  if (was == NK_SplatNode || now == NK_SplatNode)
    pm_flags_clear_up(nt, id, 1, NT_PMF_STALE_ARGS | NT_PMF_STALE_ARR);
  else if (was == NK_KeywordHashNode || now == NK_KeywordHashNode ||
           was == NK_ForwardingArgumentsNode || now == NK_ForwardingArgumentsNode ||
           was == NK_BlockArgumentNode || now == NK_BlockArgumentNode)
    pm_flags_clear_up(nt, id, 1, NT_PMF_STALE_ARGS);
  if (was == NK_AssocSplatNode || now == NK_AssocSplatNode)
    pm_flags_clear_up(nt, id, 2, NT_PMF_STALE_ARGS | NT_PMF_STALE_KWH);
  else if (was == NK_AssocNode || was == NK_SymbolNode)
    pm_flags_clear_up(nt, id, 2, NT_PMF_STALE_KWH);
  if (was == NK_StringNode || now == NK_StringNode ||
      was == NK_InterpolatedStringNode || now == NK_InterpolatedStringNode ||
      was == NK_EmbeddedStatementsNode || now == NK_EmbeddedStatementsNode ||
      was == NK_EmbeddedVariableNode || now == NK_EmbeddedVariableNode)
    nt->pm_flags_stale |= NT_PMF_STALE_ISTR;
}
void nt_put_name_sym(NodeTable *nt, int id, SpSymId sym) {
  if (sym && nt->sym_len[sym] == 16 && memcmp(nt->sym_cstr[sym], "__cext_extension", 16) == 0)
    nt->has_cext_decls = 1;
  SpNode *nd = node_put(nt, id);
  if (nd && !nd->name_sym) nd->name_sym = sym;
}
void nt_put_str_sym(NodeTable *nt, int id, const char *key, SpSymId sym) {
  if (!sym) return;
  size_t klen = strlen(key);
  if (klen == 4 && memcmp(key, "name", 4) == 0) {
    nt_put_name_sym(nt, id, sym);
    return;
  }
  SpNode *nd = node_put(nt, id);
  if (nd) {
    if (nt_is_lit_str_kind((NodeKind)nd->kind)) nt->lit_str_ver++;
    node_add_str(nt, nd, key, klen, (char *)nt->sym_cstr[sym], nt->sym_len[sym], 1);
  }
}
void nt_put_str(NodeTable *nt, int id, const char *key, const char *val, size_t len) {
  size_t klen = strlen(key);
  if (klen == 4 && memcmp(key, "name", 4) == 0) {
    SpSymId sym = nt_sym_intern(nt, val, len);
    nt_put_name_sym(nt, id, sym);
    return;
  }
  SpNode *nd = node_put(nt, id);
  if (nd) {
    if (nt_is_lit_str_kind((NodeKind)nd->kind)) nt->lit_str_ver++;
    unsigned char pooled = 0;
    char *v = nt_val_alloc(nt, val, len, &pooled);
    node_add_str(nt, nd, key, klen, v, len, pooled);
  }
}
void nt_put_int(NodeTable *nt, int id, const char *key, long long val) {
  SpNode *nd = node_put(nt, id);
  if (!nd) return;
  if (key[0] == 'h' && sp_streq(key, "hook_cref")) nt->const_ver++;
  node_add_int(nt, nd, key, strlen(key), val);
}
static void put_ref_stored(NodeTable *nt, int id, const char *key, int child) {
  SpNode *nd = node_put(nt, id);
  if (!nd) return;
  nt_par_touch_edge(nt, id, child);
  int hs = nt_hot_ref_slot(key);
  node_add_ref(nt, nd, key, strlen(key), child);
  int slot = (hs >= 0 && ((nd->rmask >> hs) & 1)) ? (int)nd->hpos[hs] : nt_node_ref_count(nd) - 1;
  nt_place(nt, id, child, 'r', slot);
  if (nt->elab_mark > 0 && child >= 0) nt_elab_touch(nt, child);
  par_link(nt, id, child);
}
void nt_put_ref(NodeTable *nt, int id, const char *key, int child) {
  int off = nt_views_off(nt);
  put_ref_stored(nt, id, key, child);
  nt_views_on(nt, off);
}
void nt_put_arr(NodeTable *nt, int id, const char *key, int *ids, int n) {
  SpNode *nd = node_put(nt, id);
  if (!nd) { free(ids); return; }
  nt_par_touch_arr(nt, id, ids, n);
  int slot = node_add_arr(nt, nd, key, strlen(key), ids, n);
  for (int e = 0; e < n; e++) {
    nt_place(nt, id, ids[e], 'a', slot);
    if (nt->elab_mark > 0 && ids[e] >= 0) nt_elab_touch(nt, ids[e]);
    par_link(nt, id, ids[e]);
  }
}
void nt_put_content(NodeTable *nt, int id, const char *content) {
  SpNode *nd = node_put(nt, id);
  if (!nd || !content) return;
  if (nt_is_lit_str_kind((NodeKind)nd->kind)) nt->lit_str_ver++;
  size_t vlen = strlen(content);
  unsigned char pooled = 0;
  char *nv = nt_val_alloc(nt, content, vlen, &pooled);
  unsigned disc = SP_FIELD_DISC(NT_CONTENT_KEY, NT_CONTENT_KEY_LEN);
  for (int j = 0; j < nd->ns; j++) {
    if (nd->s[j].disc == disc && sp_streq(nd->s[j].key, NT_CONTENT_KEY)) {
      if (!nd->s[j].pooled) nt_retire(nt, nd->s[j].val);
      nd->s[j].val = nv;
      nd->s[j].val_len = vlen;
      nd->s[j].pooled = pooled;
      return;
    }
  }
  node_add_str(nt, nd, NT_CONTENT_KEY, NT_CONTENT_KEY_LEN, nv, vlen, pooled);
}
void nt_put_source_file(NodeTable *nt, const char *path) {
  free(nt->source_file);
  nt->source_file = dup_n(path, strlen(path));
}
void nt_put_file(NodeTable *nt, int fid, const char *path) {
  if (fid < 0) return;
  if (fid >= nt->nfiles) {
    SP_VEC_ENSURE(nt->files, nt->cfiles, fid + 1, 8);
    for (int k = nt->nfiles; k <= fid; k++) nt->files[k] = NULL;
    nt->nfiles = fid + 1;
  }
  free(nt->files[fid]);
  nt->files[fid] = dup_n(path, strlen(path));
}
void nt_insert_file_slots(NodeTable *nt, int at, int count) {
  if (!nt || at < 0 || count <= 0 || at >= nt->nfiles) return;
  int old_n = nt->nfiles;
  SP_VEC_ENSURE(nt->files, nt->cfiles, old_n + count, 8);
  memmove(nt->files + at + count, nt->files + at, sizeof(char *) * (size_t)(old_n - at));
  memset(nt->files + at, 0, sizeof(char *) * (size_t)count);
  nt->nfiles = old_n + count;
  if (at < nt->nfile_defers) {
    int od = nt->nfile_defers;
    SP_VEC_ENSURE(nt->file_defers, nt->cfile_defers, od + count, 8);
    memmove(nt->file_defers + at + count, nt->file_defers + at, (size_t)(od - at));
    memset(nt->file_defers + at, 0, (size_t)count);
    nt->nfile_defers = od + count;
  }
  if (at < nt->nfile_tier) {
    int ot = nt->nfile_tier;
    SP_VEC_ENSURE(nt->file_tier, nt->cfile_tier, ot + count, 8);
    memmove(nt->file_tier + at + count, nt->file_tier + at, (size_t)(ot - at));
    memset(nt->file_tier + at, 0, (size_t)count);
    nt->nfile_tier = ot + count;
  }
  for (int id = 0; id < nt->count; id++) {
    long long nf = nt_int(nt, id, "node_file", -1);
    if (nf >= at) nt_node_set_int(nt, id, "node_file", nf + count);
  }
}

/* ---- the text form (--dump-ast) ---- */

/* A string value on one line: the bytes that would end the record or the
   field (newline, space, NUL) and the escape character itself as %XX. */
static void dump_escaped(FILE *out, const char *s, size_t n) {
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)s[i];
    if (c == '%' || c == '\n' || c == '\r' || c == '\t' || c == ' ' || c == 0) fprintf(out, "%%%02X", c);
    else fputc(c, out);
  }
}

/* A hash of what the nodes hold: each one's type, content and fields, in
   id order. Two tables with the same hash are, for a check that compares a
   table before and after a pass, the same. */
static unsigned long long nt_hash_bytes(unsigned long long h, const void *p, size_t n) {
  const unsigned char *b = p;
  for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 1099511628211ull;
  return h;
}
static unsigned long long nt_hash_str(unsigned long long h, const char *s) {
  return s ? nt_hash_bytes(h, s, strlen(s) + 1) : nt_hash_bytes(h, "", 1);
}
unsigned long long nt_content_hash(const NodeTable *nt) {
  unsigned long long h = 14695981039346656037ull;
  h = nt_hash_bytes(h, &nt->count, sizeof nt->count);
  for (int id = 0; id < nt->count; id++) {
    const SpNode *nd = &nt->nodes[id];
    h = nt_hash_str(h, sp_kind_str(nd->kind));
    if (nd->name_sym) {
      h = nt_hash_str(h, "name");
      h = nt_hash_bytes(h, nt->sym_cstr[nd->name_sym], nt->sym_len[nd->name_sym]);
    }
    for (int j = 0; j < nd->ns; j++) {
      h = nt_hash_str(h, nd->s[j].key);
      h = nt_hash_bytes(h, nd->s[j].val, nd->s[j].val_len);
    }
    for (int k = 0; k < 4; k++)
      if ((nd->posmask >> k) & 1) {
        long long v = nd->pos[k];
        h = nt_hash_str(h, NT_POS_KEYS[k]);
        h = nt_hash_bytes(h, &v, sizeof v);
      }
    if (nd->himask & NT_HI_DECL) {
      long long v = nd->decl;
      h = nt_hash_str(h, "decl");
      h = nt_hash_bytes(h, &v, sizeof v);
    }
    if (nd->himask & NT_HI_DEPTH) {
      long long v = nd->depth;
      h = nt_hash_str(h, "depth");
      h = nt_hash_bytes(h, &v, sizeof v);
    }
    if (nd->himask & NT_HI_VALUE) {
      long long v = nd->hval;
      h = nt_hash_str(h, "value");
      h = nt_hash_bytes(h, &v, sizeof v);
    }
    if (nd->himask & NT_HI_FLAGS) {
      long long v = nd->hval;
      h = nt_hash_str(h, "flags");
      h = nt_hash_bytes(h, &v, sizeof v);
    }
    for (int j = 0; j < nd->ni; j++) {
      h = nt_hash_str(h, nd->i[j].key);
      h = nt_hash_bytes(h, &nd->i[j].val, sizeof nd->i[j].val);
    }
    for (int k = 0; k < NT_CF_COUNT; k++)
      if ((nd->cmask >> k) & 1) {
        long long v = (nd->cflags >> k) & 1;
        h = nt_hash_str(h, NT_CFLAG_KEYS[k]);
        h = nt_hash_bytes(h, &v, sizeof v);
      }
    int nrefs = nt_node_ref_count(nd);
    for (int j = 0; j < nrefs; j++) {
      int loc = nt_node_ref_locate(nd, j);
      const char *rk = loc >= 0 ? NT_HREF_KEYS[loc] : nd->r[-loc - 1].key;
      int rv = loc >= 0 ? nd->href[loc] : nd->r[-loc - 1].ref;
      h = nt_hash_str(h, rk);
      h = nt_hash_bytes(h, &rv, sizeof rv);
    }
    unsigned htag = NT_HARR_TAG(nd);
    if (htag) {
      h = nt_hash_str(h, NT_HARR_KEYS[htag]);
      h = nt_hash_bytes(h, nd->harr, sizeof(int) * (size_t)nd->harr_n);
    }
    for (int j = 0; j < nd->na; j++) {
      h = nt_hash_str(h, nd->a[j].key);
      h = nt_hash_bytes(h, nd->a[j].ids, sizeof(int) * (size_t)nd->a[j].n);
    }
    uint64_t pf = nt->pass_flags && id < nt->pass_flags_cap ? nt->pass_flags[id] : 0;
    int cid = nt_const_id(nt, id);
    h = nt_hash_bytes(h, &pf, sizeof pf);
    h = nt_hash_bytes(h, &cid, sizeof cid);
  }
  for (int i = 0; i < nt->nload_cands; i++) {
    h = nt_hash_bytes(h, &nt->load_cands[i].node, sizeof nt->load_cands[i].node);
    h = nt_hash_bytes(h, &nt->load_cands[i].n, sizeof nt->load_cands[i].n);
    h = nt_hash_bytes(h, nt->load_cands[i].files, sizeof(int) * (size_t)nt->load_cands[i].n);
  }
  return h;
}

void nt_dump(const NodeTable *nt, FILE *out) {
  fprintf(out, "ROOT %d\n", nt->root_id);
  if (nt->file_roots && nt->nfile_roots > 1) {
    for (int f = 0; f < nt->nfile_roots; f++)
      fprintf(out, "FILE_ROOT %d %d\n", f, nt->file_roots[f]);
  }
  if (nt->source_file) {
    fputs("SOURCE_FILE ", out);
    dump_escaped(out, nt->source_file, strlen(nt->source_file));
    fputc('\n', out);
  }
  for (int f = 0; f < nt->nfiles; f++) {
    if (!nt->files[f]) continue;
    fprintf(out, "FILE %d ", f);
    dump_escaped(out, nt->files[f], strlen(nt->files[f]));
    fputc('\n', out);
  }
  for (int id = 0; id < nt->count; id++) {
    const SpNode *nd = &nt->nodes[id];
    if (nd->kind) fprintf(out, "N %d %s\n", id, sp_kind_names[nd->kind - 1]);
    if (nd->name_sym) {
      fprintf(out, "S %d name ", id);
      dump_escaped(out, nt->sym_cstr[nd->name_sym], nt->sym_len[nd->name_sym]);
      fputc('\n', out);
    }
    const char *fcontent = NULL;
    for (int j = 0; j < nd->ns; j++) {
      if (nd->s[j].key[0] == '\001') { fcontent = nd->s[j].val; continue; }
      fprintf(out, "S %d %s ", id, nd->s[j].key);
      dump_escaped(out, nd->s[j].val, nd->s[j].val_len);
      fputc('\n', out);
    }
    for (int k = 0; k < 4; k++) if ((nd->posmask >> k) & 1) fprintf(out, "I %d %s %d\n", id, NT_POS_KEYS[k], nd->pos[k]);
    if (nd->himask & NT_HI_DECL)  fprintf(out, "I %d decl %d\n", id, nd->decl);
    if (nd->himask & NT_HI_DEPTH) fprintf(out, "I %d depth %u\n", id, (unsigned)nd->depth);
    if (nd->himask & NT_HI_VALUE) fprintf(out, "I %d value %lld\n", id, nd->hval);
    if (nd->himask & NT_HI_FLAGS) fprintf(out, "I %d flags %lld\n", id, nd->hval);
    for (int j = 0; j < nd->ni; j++) fprintf(out, "I %d %s %lld\n", id, nd->i[j].key, nd->i[j].val);
    for (int k = 0; k < NT_CF_COUNT; k++) if ((nd->cmask >> k) & 1) fprintf(out, "I %d %s %d\n", id, NT_CFLAG_KEYS[k], (int)((nd->cflags >> k) & 1));
    if (fcontent) fprintf(out, "F %d value %s\n", id, fcontent);
    int nrefs = nt_node_ref_count(nd);
    for (int j = 0; j < nrefs; j++) {
      int loc = nt_node_ref_locate(nd, j);
      const char *rk = loc >= 0 ? NT_HREF_KEYS[loc] : nd->r[-loc - 1].key;
      int rv = loc >= 0 ? nd->href[loc] : nd->r[-loc - 1].ref;
      fprintf(out, "R %d %s %d\n", id, rk, rv);
    }
    unsigned htag = NT_HARR_TAG(nd);
    if (htag) {
      fprintf(out, "A %d %s ", id, NT_HARR_KEYS[htag]);
      for (int k = 0; k < nd->harr_n; k++) fprintf(out, k ? ",%d" : "%d", nd->harr[k]);
      fputc('\n', out);
    }
    for (int j = 0; j < nd->na; j++) {
      fprintf(out, "A %d %s ", id, nd->a[j].key);
      for (int k = 0; k < nd->a[j].n; k++) fprintf(out, k ? ",%d" : "%d", nd->a[j].ids[k]);
      fputc('\n', out);
    }
  }
}

/* Find the value node for keyword param named `kname` in a KeywordHashNode
   `kwh`: the last one when the key is written twice, as CRuby binds it. */
int kwh_lookup(const NodeTable *nt, int kwh, const char *kname) {
  if (kwh < 0 || !kname) return -1;
  int en = 0, v = -1;
  const int *elems = nt_arr(nt, kwh, "elements", &en);
  for (int e = 0; e < en; e++) {
    int key = nt_ref(nt, elems[e], "key");
    if (key < 0) continue;
    NodeKind kk = nt_kind(nt, key);
    const char *kn = (kk == NK_SymbolNode) ? nt_str(nt, key, "value") : NULL;
    if (kn && sp_streq(kn, kname)) v = nt_ref(nt, elems[e], "value");
  }
  return v;
}

/* Does MatchData#named_captures(kwh) ask for String keys? Only when the
   last symbolize_names: written is a literal false or nil (CRuby tests the
   value with RTEST) and no `**` splat follows it in the hash, since a later
   value binds the key again and wins: `(**opts, symbolize_names: false)`
   is String keys, `(symbolize_names: false, **opts)` is read as Symbol keys
   because opts may say true. A non-literal value is read as true, as it was
   before the literal false arm (#3640): the key type is fixed at compile
   time, so the analyzer (infer) and the codegen must agree, and both ask
   here. */
int kwh_named_captures_string_keys(const NodeTable *nt, int kwh) {
  if (kwh < 0) return 0;
  int en = 0, last = -1, splat_after = 0;
  const int *elems = nt_arr(nt, kwh, "elements", &en);
  for (int e = 0; e < en; e++) {
    if (nt_kind(nt, elems[e]) == NK_AssocSplatNode) { if (last >= 0) splat_after = 1; continue; }
    int key = nt_ref(nt, elems[e], "key");
    if (key < 0 || nt_kind(nt, key) != NK_SymbolNode) continue;
    const char *kn = nt_str(nt, key, "value");
    if (kn && sp_streq(kn, "symbolize_names")) { last = nt_ref(nt, elems[e], "value"); splat_after = 0; }
  }
  if (last < 0 || splat_after) return 0;
  NodeKind kvk = nt_kind(nt, last);
  return kvk == NK_FalseNode || kvk == NK_NilNode;
}

/* 1 when `kwh` is a keyword list made only of `**` spreads (`m(**a, **b)`).
   Such a list may be empty at run time, and an empty spread passes no
   argument at all (`m(1, **{})` is `m(1)`). */
int kwh_only_spreads(const NodeTable *nt, int kwh) {
  if (kwh < 0 || nt_kind(nt, kwh) != NK_KeywordHashNode) return 0;
  int en = 0; const int *el = nt_arr(nt, kwh, "elements", &en);
  if (en == 0) return 0;
  for (int e = 0; e < en; e++)
    if (nt_kind(nt, el[e]) != NK_AssocSplatNode) return 0;
  return 1;
}

/* True if the subtree at `id` reads a local variable named `name`. */
int subtree_reads_local(const NodeTable *nt, int id, const char *name) {
  if (id < 0 || !name) return 0;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_NONE) return 0;
  if (k == NK_LocalVariableReadNode) {
    const char *n = nt_str(nt, id, "name");
    if (n && sp_streq(n, name)) return 1;
  }
  int ch;
  for (NtChildIter ci = nt_children(nt, id); nt_child_next(nt, &ci, &ch); )
    if (subtree_reads_local(nt, ch, name)) return 1;
  return 0;
}

/* A walk that marks the nodes it collects begins: no mark an earlier one
   left looks current. */
static void nt_mark_begin(NodeTable *nt) {
  nt_aux(nt, nt->count - 1);
  if (++nt->clone_gen == 0) {   /* wrapped: no mark may look current */
    for (int i = 0; i < nt->aux_cap; i++) nt->aux[i].mark = 0;
    nt->clone_gen = 1;
  }
}

/* Does node id open a scope of its own: a block, a lambda, a def or a class body? */
static int nt_owns_scope(const NodeTable *nt, int id) {
  NodeKind k = nt_kind(nt, id);
  return nt_is_block_kind(k) || nt_is_scope_owner_kind(k);
}
/* Collect the subtree node ids reachable from `id` via ref + array fields,
   each marked as in the walk being made (a clone's, nt_subtree_ids'); `outer`
   stops at the scopes opened under it, NT_CLONE_ONE at the node itself. */
enum { NT_CLONE_ONE = 2 };
static void nt_subtree_collect(NodeTable *nt, int id, int outer, int **list, int *n, int *cap) {
  if (id < 0 || id >= nt->count || nt->aux[id].mark == nt->clone_gen) return;
  if (outer == 1 && nt_owns_scope(nt, id)) return;
  nt->aux[id].mark = nt->clone_gen;
  SP_VEC_ENSURE(*list, *cap, *n + 1, 64);
  (*list)[(*n)++] = id;
  if (outer == NT_CLONE_ONE) return;
  SpNode *nd = &nt->nodes[id];
  int nrefs = nt_node_ref_count(nd);
  for (int j = 0; j < nrefs; j++) {
    int loc = nt_node_ref_locate(nd, j);
    nt_subtree_collect(nt, loc >= 0 ? nd->href[loc] : nd->r[-loc - 1].ref, outer, list, n, cap);
  }
  if (NT_HARR_TAG(nd))
    for (int k = 0; k < nd->harr_n; k++) nt_subtree_collect(nt, nd->harr[k], outer, list, n, cap);
  for (int j = 0; j < nd->na; j++)
    for (int k = 0; k < nd->a[j].n; k++) nt_subtree_collect(nt, nd->a[j].ids[k], outer, list, n, cap);
}

/* A field's node id in the clone: its copy for a node of the subtree */
static int nt_clone_map(const NodeTable *nt, int base, int id) {
  return id >= 0 && id < base && nt->aux[id].mark == nt->clone_gen ? nt->aux[id].to : id;
}

int *nt_subtree_ids(NodeTable *nt, const int *roots, int n, int *out) {
  int cap = 64, sn = 0;
  int *list = sp_xmalloc(sizeof(int) * (size_t)cap);
  if (nt->count > 0) {
    nt_mark_begin(nt);
    for (int i = 0; i < n; i++) nt_subtree_collect(nt, roots[i], 0, &list, &sn, &cap);
  }
  *out = sn;
  return list;
}

/* Retype every node of the subtree at `id` to a NilNode: a desugar that
   replaced the subtree leaves it out of the program, and the passes that
   walk the node table by id rather than by tree would still see its
   definitions, block parameters and locals, and declare each of them
   (rooted) in main. A NilNode is what those passes skip. A replaced subtree
   stays visible to such by-id walks; making its detachment real belongs to
   the load-phase elaborator's work (#9898). */
static void subtree_blank_stored(NodeTable *nt, int id) {
  if (id < 0 || id >= nt->count) return;
  SpNode *nd = &nt->nodes[id];
  if (nd->rmask)
    for (int k = 0; k < NT_HREF_COUNT; k++)
      if ((nd->rmask >> k) & 1) subtree_blank_stored(nt, nd->href[k]);
  for (int j = 0; j < nd->nr; j++) subtree_blank_stored(nt, nd->r[j].ref);
  if (NT_HARR_TAG(nd))
    for (int k = 0; k < nd->harr_n; k++) subtree_blank_stored(nt, nd->harr[k]);
  for (int j = 0; j < nd->na; j++)
    for (int k = 0; k < nd->a[j].n; k++) subtree_blank_stored(nt, nd->a[j].ids[k]);
  nt_node_set_kind(nt, id, NK_NilNode);
}
void nt_subtree_blank(NodeTable *nt, int id) {
  int off = nt_views_off(nt);
  subtree_blank_stored(nt, id);
  nt_views_on(nt, off);
}

/* Deep-clone the subtree rooted at `root`, appending fresh nodes to the
   table and remapping internal child references. Refs/array elements that
   point outside the subtree are kept verbatim. Returns the new root id, or
   -1 for a root outside the table. Grows nt->count; callers must resize parallel per-node
   arrays (Compiler.ntype / .nscope) to match afterward. */
static int clone_nodes_stored(NodeTable *nt, int root, int outer) {
  if (root < 0 || root >= nt->count) return -1;
  int base = nt->count;
  nt_mark_begin(nt);
  int cap = 64, sn = 0;
  int *list = sp_xmalloc(sizeof(int) * (size_t)cap);
  nt_subtree_collect(nt, root, outer, &list, &sn, &cap);
  for (int i = 0; i < sn; i++) nt->aux[list[i]].to = base + i;
  /* by doubling, as nt_new_node grows it: a resize to the count each time
     copied the whole table per clone */
  SP_VEC_ENSURE(nt->nodes, nt->node_cap, base + sn, 256);
  memset(&nt->nodes[base], 0, sizeof(SpNode) * (size_t)sn);
  if (nt->pass_flags) {
    nt_pass_flags_ensure(nt, base + sn);
    memset(&nt->pass_flags[base], 0, sizeof *nt->pass_flags * (size_t)sn);
    for (int i = 0; i < sn; i++) {
      if (list[i] < nt->pass_flags_cap) {
        uint64_t pf = nt->pass_flags[list[i]];
        nt->pass_flags[base + i] = pf;
        if (pf & NT_PF_BUILTIN_ONLY) nt->builtin_marks++;
      }
    }
  }
  if (nt->const_id) {
    nt_const_id_ensure(nt, base + sn);
    memset(&nt->const_id[base], 0, sizeof(int) * (size_t)sn);
    for (int i = 0; i < sn; i++)
      if (list[i] < nt->const_id_cap) nt->const_id[base + i] = nt->const_id[list[i]];
  }
  for (int i = 0; i < sn; i++) {
    SpNode *src = &nt->nodes[list[i]];
    SpNode *dst = &nt->nodes[base + i];
    dst->kind = src->kind;
    dst->name_sym = src->name_sym;
    dst->ns = dst->cs = src->ns;
    if (src->ns) { dst->s = sp_xmalloc(sizeof(SpStrField) * (size_t)src->ns);
      for (int j = 0; j < src->ns; j++) {
        dst->s[j].key = src->s[j].key; dst->s[j].disc = src->s[j].disc;
        dst->s[j].val_len = src->s[j].val_len;
        if (src->s[j].pooled) {
          dst->s[j].pooled = 1;
          dst->s[j].val = src->s[j].val;
        }
        else {
          dst->s[j].pooled = 0;
          dst->s[j].val = dup_n(src->s[j].val, src->s[j].val_len);
        }
      } }
    memcpy(dst->pos, src->pos, sizeof dst->pos); dst->posmask = src->posmask;
    dst->cflags = src->cflags; dst->cmask = src->cmask; dst->pm_flags = src->pm_flags;
    dst->himask = src->himask; dst->depth = src->depth; dst->hval = src->hval;
    if (src->himask & NT_HI_DECL) dst->decl = nt_clone_map(nt, base, src->decl);
    dst->ni = dst->ci = src->ni;
    if (src->ni) { dst->i = sp_xmalloc(sizeof(SpIntField) * (size_t)src->ni);
      for (int j = 0; j < src->ni; j++) {
        dst->i[j].key = src->i[j].key; dst->i[j].disc = src->i[j].disc;
        /* a local's decl or enum_self_result names a node: map to its copy when in the clone, else keep */
        dst->i[j].val = (!strcmp(src->i[j].key, "decl") || !strcmp(src->i[j].key, "enum_self_result"))
                        ? nt_clone_map(nt, base, (int)src->i[j].val) : src->i[j].val;
        if (!strcmp(src->i[j].key, "struct_parent_node")) { nt->elab_ver++; nt->elab_touched = 1; }
      } }
    dst->rmask = src->rmask;
    if (src->rmask) {
      memcpy(dst->hpos, src->hpos, sizeof dst->hpos);
      for (int k = 0; k < NT_HREF_COUNT; k++)
        if ((src->rmask >> k) & 1) dst->href[k] = nt_clone_map(nt, base, src->href[k]);
    }
    dst->nr = dst->cr = src->nr;
    if (src->nr) { dst->r = sp_xmalloc(sizeof(SpRefField) * (size_t)src->nr);
      for (int j = 0; j < src->nr; j++) {
        dst->r[j].key = src->r[j].key;
        dst->r[j].disc = src->r[j].disc;
        dst->r[j].ref = nt_clone_map(nt, base, src->r[j].ref);
      } }
    if (NT_HARR_TAG(src)) {
      dst->harr_n = src->harr_n;
      if (src->harr_n > 0) {
        dst->harr = sp_xmalloc(sizeof(int) * (size_t)src->harr_n);
        for (int k = 0; k < src->harr_n; k++) dst->harr[k] = nt_clone_map(nt, base, src->harr[k]);
      }
    }
    dst->na = dst->ca = src->na;
    if (src->na) { dst->a = sp_xmalloc(sizeof(SpArrField) * (size_t)src->na);
      for (int j = 0; j < src->na; j++) {
        dst->a[j].key = src->a[j].key;
        dst->a[j].disc = src->a[j].disc;
        dst->a[j].n = src->a[j].n;
        dst->a[j].ids = sp_xmalloc(sizeof(int) * (size_t)src->a[j].n);
        for (int k = 0; k < src->a[j].n; k++) dst->a[j].ids[k] = nt_clone_map(nt, base, src->a[j].ids[k]);
      } }
  }
  nt->count = base + sn;
  /* each copy is the appending pass's next one of its source */
  nt_aux(nt, nt->count - 1);
  nt_aux_reset(nt, base, nt->count);
  if (nt->orig_lo) for (int i = 0; i < sn; i++) nt_set_origin(nt, base + i, list[i], 'c', 0);
  /* a copy of a scope is the same declaration of its locals as its source, run at another place: it keeps the
     slots, and names the scope it is a copy of (the first of a chain of copies) */
  for (int i = 0; i < sn; i++) {
    NodeKind k = nt_kind(nt, base + i);
    if (k == NK_BlockNode || k == NK_LambdaNode || k == NK_ClassNode || k == NK_ModuleNode || k == NK_DefNode)
      nt_node_set_int(nt, base + i, "clone_of", nt_int(nt, list[i], "clone_of", list[i]));
    if (k == NK_LoadNode && nt->nload_cands) {
      int nc = 0;
      const int *cf = nt_load_cands(nt, list[i], &nc);
      if (nc > 0) nt_add_load_cands(nt, base + i, cf, nc);
    }
    if (nt_is_lvw_kind(k)) nt->lvw_ver++;
    if (nt_is_const_write_or_hdr_kind(k)) nt->const_ver++;
    if (nt_is_lit_str_kind(k)) nt->lit_str_ver++;
  }
  nt->version++; nt->edits++;
  par_cover(nt);
  for (int i = 0; i < sn; i++) par_node(nt, base + i);
  free(list);
  return base;   /* the root is the first node collected */
}
static int nt_clone_nodes(NodeTable *nt, int root, int outer) {
  int off = nt_views_off(nt);
  int r = clone_nodes_stored(nt, root, outer);
  nt_views_on(nt, off);
  return r;
}

int nt_clone_subtree(NodeTable *nt, int root) { return nt_clone_nodes(nt, root, 0); }

/* See node_table.h */
int nt_clone_outer(NodeTable *nt, int root) {
  return root >= 0 && root < nt->count && nt_owns_scope(nt, root) ? root : nt_clone_nodes(nt, root, 1);
}

/* See node_table.h */
int nt_clone_node(NodeTable *nt, int id) { return nt_clone_nodes(nt, id, NT_CLONE_ONE); }

/* ---- synthetic node construction ---- */

static void nki_retyped(NodeTable *nt, int id, NodeKind was);
static void nki_drop(NodeTable *nt);

/* Retype an existing node in place. A desugar that rewrites one construct
   into another (a CallOperatorWriteNode into the writer CallNode Ruby means)
   has to keep the id: the parent's ref names it. */
void nt_node_set_kind(NodeTable *nt, int id, NodeKind now) {
  if (id < 0 || id >= nt->count || now < 0 || now >= NK__COUNT) return;
  NodeKind was = (NodeKind)nt->nodes[id].kind;
  SpNode *nd = &nt->nodes[id];
  nt_low_touch(nt, id);
  nt_elab_touch(nt, id);
  nt_sof_touch(nt, id);
  nd->kind = (unsigned char)now;
  nd->pm_flags = 0;
  pm_flags_on_retype(nt, id, was, now);
  nt->version++; nt->edits++; nt_note_edited(nt, id);
  nki_retyped(nt, id, was);
}
void nt_node_set_type(NodeTable *nt, int id, const char *type) {
  if (!type) return;
  nt_node_set_kind(nt, id, sp_kind_from_name(type));
}
/* See node_table.h. */
void nt_node_park(NodeTable *nt, int id, unsigned char *kind, unsigned char *flags) {
  if (id < 0 || id >= nt->count) return;
  *kind = nt->nodes[id].kind; *flags = nt->nodes[id].pm_flags;
  nt_node_set_kind(nt, id, NK_NilNode);
}
void nt_node_unpark(NodeTable *nt, int id, unsigned char kind, unsigned char flags) {
  if (id < 0 || id >= nt->count || !kind || kind >= NK__COUNT) return;
  nt_node_set_kind(nt, id, (NodeKind)kind);
  nt->nodes[id].pm_flags = flags;
}
int nt_new_kind(NodeTable *nt, NodeKind kind) {
  if (kind < 0 || kind >= NK__COUNT) kind = NK_NONE;
  SP_VEC_ENSURE(nt->nodes, nt->node_cap, nt->count + 1, 8);
  int id = nt->count++;
  nt->version++; nt->edits++;
  nt_aux_reset(nt, id, id + 1);
  SpNode *nd = &nt->nodes[id];
  memset(nd, 0, sizeof(SpNode));
  if (nt->pass_flags && id < nt->pass_flags_cap) {
    if ((nt->pass_flags[id] & NT_PF_BUILTIN_ONLY) && nt->builtin_marks > 0) nt->builtin_marks--;
    nt->pass_flags[id] = 0;
  }
  if (nt->const_id && id < nt->const_id_cap) nt->const_id[id] = 0;
  nd->kind = (unsigned char)kind;
  if (nt_is_lvw_kind(kind)) nt->lvw_ver++;
  if (nt_is_const_write_or_hdr_kind(kind)) nt->const_ver++;
  if (nt_is_lit_str_kind(kind)) nt->lit_str_ver++;
  par_cover(nt);
  return id;
}
int nt_new_node(NodeTable *nt, const char *type) {
  return nt_new_kind(nt, sp_kind_from_name(type));
}
int nt_appended_only_local_reads(const NodeTable *nt, int from) {
  if (from < 0) return 0;
  for (int n = from; n < nt->count; n++)
    if (nt_kind(nt, n) != NK_LocalVariableReadNode) return 0;
  return 1;
}
int nt_new_const_read(NodeTable *nt, const char *name) {
  unsigned cv = nt->const_ver;
  int id = nt_new_kind(nt, NK_ConstantReadNode);
  if (id < 0) return -1;
  nt_node_set_str(nt, id, "name", name);
  nt->const_ver = cv;
  return id;
}
int nt_new_const_path(NodeTable *nt, int like, const char *name, int parent) {
  unsigned cv = nt->const_ver;
  int id = nt_new_kind(nt, NK_ConstantPathNode);
  if (id < 0) return -1;
  nt_copy_loc(nt, id, like);
  nt_node_set_str(nt, id, "name", name);
  nt_node_set_ref(nt, id, "parent", parent);
  /* (made whole before any reader sees it: an append, as nt_new_node's of a
     constant read, which bumps no const_ver) */
  nt->const_ver = cv;
  return id;
}
NtStamp nt_stamp(const NodeTable *nt) {
  NtStamp s = { nt->version };
  return s;
}
int nt_stamp_holds(const NodeTable *nt, NtStamp s) {
  return nt->version == s.version;
}
int nt_new_int(NodeTable *nt, long long v) {
  int n = nt_new_kind(nt, NK_IntegerNode);
  nt_node_set_int(nt, n, "value", v);
  return n;
}

void nt_copy_loc(NodeTable *nt, int id, int like) {
  nt_node_set_int(nt, id, "node_line", nt_int(nt, like, "node_line", 0));
  nt_node_set_int(nt, id, "node_file", nt_int(nt, like, "node_file", 0));
  nt_node_set_int(nt, id, "node_col", nt_int(nt, like, "node_col", 0));
}

int nt_new_str_like(NodeTable *nt, int like, const char *s) {
  int n = nt_new_kind(nt, NK_StringNode);
  if (n < 0) return -1;
  if (like >= 0) nt_copy_loc(nt, n, like);
  nt_node_set_str(nt, n, "unescaped", s);
  nt_node_set_str(nt, n, "content", s);
  return n;
}

int nt_str_freeze(NodeTable *nt, int n) {
  if (n >= 0) nt_node_set_int(nt, n, "fzl", 1);
  return n;
}

int nt_new_frozen_str_like(NodeTable *nt, int like, const char *s) {
  return nt_str_freeze(nt, nt_new_str_like(nt, like, s));
}

/* Is the Symbol key of element `at` of the n keyword elements ELS given again by a later one? (the last one stands) */
int kw_key_again(const NodeTable *nt, const int *els, int at, int n) {
  const char *kn = nt_str(nt, nt_ref(nt, els[at], "key"), "value");
  for (int i = at + 1; kn && i < n; i++) {
    int key = nt_kind(nt, els[i]) == NK_AssocNode ? nt_ref(nt, els[i], "key") : -1;
    if (key >= 0 && nt_kind(nt, key) == NK_SymbolNode && sp_streq(nt_str(nt, key, "value"), kn)) return 1;
  }
  return 0;
}

/* Whether the subtree reads local `nm`, counting the read an operator,
   `||=` or `&&=` write makes of its own target. */
static int subtree_reads_local_nm(const NodeTable *nt, int id, const char *nm) {
  if (id < 0) return 0;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_LocalVariableReadNode || k == NK_LocalVariableOperatorWriteNode ||
      k == NK_LocalVariableOrWriteNode || k == NK_LocalVariableAndWriteNode) {
    const char *n = nt_str(nt, id, "name");
    if (n && sp_streq(n, nm)) return 1;
  }
  int nr = nt_num_refs(nt, id);
  for (int i = 0; i < nr; i++)
    if (subtree_reads_local_nm(nt, nt_ref_at(nt, id, i), nm)) return 1;
  int na = nt_num_arrs(nt, id);
  for (int i = 0; i < na; i++) {
    int n = 0; const int *ids = nt_arr_at(nt, id, i, &n);
    for (int j = 0; j < n; j++)
      if (subtree_reads_local_nm(nt, ids[j], nm)) return 1;
  }
  return 0;
}

static int masgn_targets_local_nm(const NodeTable *nt, int id, const char *nm) {
  if (id < 0) return 0;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_LocalVariableTargetNode) return nt_str(nt, id, "name") && sp_streq(nt_str(nt, id, "name"), nm);
  if (k == NK_SplatNode) return masgn_targets_local_nm(nt, nt_ref(nt, id, "expression"), nm);
  if (k != NK_MultiWriteNode && k != NK_MultiTargetNode) return 0;
  static const char *const sides[] = { "lefts", "rights" };
  for (int s = 0; s < 2; s++) {
    int n = 0; const int *ts = nt_arr(nt, id, sides[s], &n);
    for (int i = 0; i < n; i++) if (masgn_targets_local_nm(nt, ts[i], nm)) return 1;
  }
  return masgn_targets_local_nm(nt, nt_ref(nt, id, "rest"), nm);
}

int stmts_read_local_first(const NodeTable *nt, int stmts, const char *nm) {
  int bn = 0; const int *bb = stmts >= 0 ? nt_arr(nt, stmts, "body", &bn) : NULL;
  for (int j = 0; j < bn; j++) {
    if (nt_kind(nt, bb[j]) == NK_LocalVariableWriteNode && nt_str(nt, bb[j], "name") &&
        sp_streq(nt_str(nt, bb[j], "name"), nm) &&
        !subtree_reads_local_nm(nt, nt_ref(nt, bb[j], "value"), nm))
      return 0;
    if (nt_kind(nt, bb[j]) == NK_MultiWriteNode && masgn_targets_local_nm(nt, bb[j], nm) &&
        !subtree_reads_local_nm(nt, bb[j], nm))
      return 0;
    if (nt_kind(nt, bb[j]) == NK_BeginNode && nt_ref(nt, bb[j], "rescue_clause") < 0 &&
        nt_ref(nt, bb[j], "else_clause") < 0 && !subtree_reads_local_nm(nt, nt_ref(nt, bb[j], "ensure_clause"), nm)) {
      int r = stmts_read_local_first(nt, nt_ref(nt, bb[j], "statements"), nm);
      if (r >= 0) return r;
      continue;
    }
    if (subtree_reads_local_nm(nt, bb[j], nm)) return 1;
  }
  return -1;
}

/* Turn an existing node INTO a node of another type, dropping every field it
   carried. A desugar that rewrites one construct as another needs the result
   to BE the new node rather than a wrapper around it, because consumers
   pattern-match on the node type -- `p []` reads its argument's own kind to
   build the empty literal, and a wrapper hides it. The id is stable, so
   parents and the scope map keep pointing at the right place. */
static void reset_kind_stored(NodeTable *nt, int id, NodeKind now) {
  SpNode *nd = (SpNode *)node_at(nt, id);
  if (!nd) return;
  if (now < 0 || now >= NK__COUNT) now = NK_NONE;
  NodeKind was = nt_kind(nt, id);
  nt->version++; nt->edits++; nt_note_edited(nt, id);
  nt->par_ver++;
  if (nt_is_const_ref_or_hdr_kind(was)) nt->const_ver++;
  if (nt_is_lit_str_kind(was)) nt->lit_str_ver++;
  nt_low_touch(nt, id);
  nt_elab_touch(nt, id);
  nt_sof_touch(nt, id);
  nd->name_sym = SP_SYM_NONE;
  for (int j = 0; j < nd->ns; j++) if (!nd->s[j].pooled) nt_retire(nt, nd->s[j].val);
  int nk = 0, *kids = NULL;
  if (nt->par || (nt->elab_mark > 0 && !nt->elab_touched)) {
    if (NT_HARR_TAG(nd)) nk += nd->harr_n;
    for (int j = 0; j < nd->na; j++) nk += nd->a[j].n;
    kids = sp_xmalloc(sizeof(int) * ((size_t)nk + (size_t)nd->nr + NT_HREF_COUNT + 1));
    nk = 0;
    if (nd->rmask)
      for (int k = 0; k < NT_HREF_COUNT; k++)
        if ((nd->rmask >> k) & 1) kids[nk++] = nd->href[k];
    for (int j = 0; j < nd->nr; j++) kids[nk++] = nd->r[j].ref;
    if (NT_HARR_TAG(nd)) for (int e = 0; e < nd->harr_n; e++) kids[nk++] = nd->harr[e];
    for (int j = 0; j < nd->na; j++) for (int e = 0; e < nd->a[j].n; e++) kids[nk++] = nd->a[j].ids[e];
  }
  for (int j = 0; j < nd->ni; j++)
    if (sp_streq(nd->i[j].key, "struct_parent_node")) { nt->elab_touched = 1; break; }
  free(nd->harr); nd->harr = NULL; nd->harr_n = 0;
  for (int j = 0; j < nd->na; j++) free(nd->a[j].ids);
  nd->ns = nd->ni = nd->nr = nd->na = 0;
  nd->rmask = 0;
  for (int i = 0; i < nk; i++) {
    if (kids[i] >= 0) nt_elab_touch(nt, kids[i]);
    par_unlink(nt, id, kids[i]);
  }
  free(kids);
  nd->posmask = 0;
  nd->himask = 0;
  nd->decl = 0;
  nd->depth = 0;
  nd->hval = 0;
  nd->cflags = 0;
  nd->cmask = 0;
  nd->pm_flags = 0;
  if (nt->pass_flags && id < nt->pass_flags_cap) {
    if ((nt->pass_flags[id] & NT_PF_BUILTIN_ONLY) && nt->builtin_marks > 0) nt->builtin_marks--;
    nt->pass_flags[id] = 0;
  }
  if (nt->const_id && id < nt->const_id_cap) nt->const_id[id] = 0;
  nd->kind = (unsigned char)now;
  pm_flags_on_retype(nt, id, was, now);
  nki_retyped(nt, id, was);
}
void nt_node_reset_kind(NodeTable *nt, int id, NodeKind now) {
  int off = nt_views_off(nt);
  reset_kind_stored(nt, id, now);
  nt_views_on(nt, off);
}

void nt_node_reset(NodeTable *nt, int id, const char *type) {
  nt_node_reset_kind(nt, id, sp_kind_from_name(type));
}

void nt_node_reset_kind_keep_loc(NodeTable *nt, int id, NodeKind kind) {
  SpNode *nd = (SpNode *)node_at(nt, id);
  if (!nd) return;
  unsigned char locmask = (unsigned char)(nd->posmask & 7u);
  int loc[3] = { nd->pos[0], nd->pos[1], nd->pos[2] };
  nt_node_reset_kind(nt, id, kind);
  nd->posmask = locmask;
  nd->pos[0] = loc[0];
  nd->pos[1] = loc[1];
  nd->pos[2] = loc[2];
}

void nt_node_reset_keep_loc(NodeTable *nt, int id, const char *type) {
  nt_node_reset_kind_keep_loc(nt, id, sp_kind_from_name(type));
}

void nt_node_set_name_sym(NodeTable *nt, int id, SpSymId sym) {
  SpNode *nd = (SpNode *)node_at(nt, id);
  if (!nd) return;
  nt->version++; nt->edits++; nt_note_edited(nt, id);
  if (nt_is_lvw_kind(nt_kind(nt, id))) nt_lvw_touch(nt, id);
  if (nt_is_const_ref_or_hdr_kind(nt_kind(nt, id))) nt->const_ver++;
  if (nt_is_lit_str_kind(nt_kind(nt, id))) nt->lit_str_ver++;
  nt_low_touch(nt, id);
  if (nd->name_sym != sym && nt_str_key_affects_elab(nt_kind(nt, id), "name", 4)) nt_elab_touch(nt, id);
  nt_sof_touch_rename(nt, id, nd->name_sym, sym);
  if (sym && nt->sym_len[sym] == 16 && memcmp(nt->sym_cstr[sym], "__cext_extension", 16) == 0)
    nt->has_cext_decls = 1;
  /* A constant's ConstId is of the name it had: renaming clears it. */
  if (nt->const_id && id < nt->const_id_cap) nt->const_id[id] = 0;
  nd->name_sym = sym;
}

static void node_set_str_len(NodeTable *nt, int id, const char *key, const char *val, size_t vlen) {
  size_t klen = strlen(key);
  if (klen == 4 && memcmp(key, "name", 4) == 0) {
    SpSymId sym = nt_sym_intern(nt, val, vlen);
    nt_node_set_name_sym(nt, id, sym);
    return;
  }
  SpNode *nd = (SpNode *)node_at(nt, id);
  if (!nd) return;
  nt->version++; nt->edits++; nt_note_edited(nt, id);
  if (nt_is_lvw_kind(nt_kind(nt, id))) nt_lvw_touch(nt, id);
  if (nt_is_const_ref_or_hdr_kind(nt_kind(nt, id))) nt->const_ver++;
  if (nt_is_lit_str_kind(nt_kind(nt, id))) nt->lit_str_ver++;
  nt_low_touch(nt, id);
  nt_sof_touch_str(nt, id, key);
  int elab_str = nt_str_key_affects_elab(nt_kind(nt, id), key, klen);
  unsigned char pooled = 0;
  char *nv = nt_val_alloc(nt, val, vlen, &pooled);
  unsigned disc = SP_FIELD_DISC(key, klen);
  for (int j = 0; j < nd->ns; j++)
    if (nd->s[j].disc == disc && sp_streq(nd->s[j].key, key)) {
      if (elab_str && (nd->s[j].val_len != vlen || (vlen && memcmp(nd->s[j].val, val, vlen) != 0)))
        nt_elab_touch(nt, id);
      if (!nd->s[j].pooled) nt_retire(nt, nd->s[j].val);
      nd->s[j].val = nv; nd->s[j].val_len = vlen; nd->s[j].pooled = pooled; return;
    }
  if (elab_str) nt_elab_touch(nt, id);
  node_add_str(nt, nd, key, klen, nv, vlen, pooled);
}

void nt_node_set_str(NodeTable *nt, int id, const char *key, const char *val) {
  node_set_str_len(nt, id, key, val, strlen(val));
}

static void node_set_int(NodeTable *nt, int id, const char *key, long long val);
void nt_node_set_int(NodeTable *nt, int id, const char *key, long long val) {
  unsigned long e0 = nt->edits;
  node_set_int(nt, id, key, val);
  nt->int_edits += nt->edits - e0;
}
static int nt_int_key_affects_elab(const char *key, size_t klen) {
  switch (klen) {
    case 5:  return memcmp(key, "value", 5) == 0 || memcmp(key, "flags", 5) == 0;
    case 7:  return memcmp(key, "load_by", 7) == 0;
    case 8:  return memcmp(key, "autoload", 8) == 0;
    case 9:  return memcmp(key, "load_stmt", 9) == 0 || memcmp(key, "hook_cref", 9) == 0;
    case 11: return memcmp(key, "cond_reopen", 11) == 0 || memcmp(key, "rescue_sure", 11) == 0 ||
                    memcmp(key, "rescue_runs", 11) == 0 || memcmp(key, "target_file", 11) == 0 ||
                    memcmp(key, "hook_sclass", 11) == 0;
    case 14: return memcmp(key, "defer_md_guard", 14) == 0 || memcmp(key, "md_guard_elsif", 14) == 0;
    case 18: return memcmp(key, "struct_parent_node", 18) == 0 ? 2 : 0;
    default: return 0;
  }
}
static void node_set_int(NodeTable *nt, int id, const char *key, long long val) {
  SpNode *nd = (SpNode *)node_at(nt, id);
  if (!nd) return;
  int ps = nt_pos_slot(key);
  if (ps >= 0) {
    if (!((nd->posmask >> ps) & 1) || nd->pos[ps] != (int)val) {
      nd->pos[ps] = (int)val; nd->posmask |= (unsigned char)(1u << ps); nt->edits++; nt_note_edited(nt, id);
    }
    return;
  }
  int cs = nt_cflag_slot(key);
  if (cs >= 0) {
    unsigned short bit = (unsigned short)(1u << cs);
    unsigned short nv = val ? bit : 0;
    if (!(nd->cmask & bit) || (nd->cflags & bit) != nv) {
      nd->cmask |= bit;
      nd->cflags = (unsigned short)((nd->cflags & ~bit) | nv);
      nt->edits++; nt_note_edited(nt, id);
      if (bit == NT_CF_ROOT_ANCHORED) nt->const_ver++;
      if (bit == NT_CF_SAFE_NAV || bit == NT_CF_ROOT_ANCHORED) nt_elab_touch(nt, id);
    }
    return;
  }
  size_t klen = strlen(key);
  if (klen == 4 && memcmp(key, "decl", 4) == 0) {
    if (nd->himask & NT_HI_DECL) {
      if (val >= INT_MIN && val <= INT_MAX) {
        if (nd->decl != (int)val) { nd->decl = (int)val; nt->edits++; nt_note_edited(nt, id); }
        return;
      }
      nd->himask &= (unsigned char)~NT_HI_DECL;
    } else if (val >= INT_MIN && val <= INT_MAX) {
      int in_cold = 0;
      unsigned ddisc = SP_FIELD_DISC("decl", 4);
      for (int j = 0; j < nd->ni; j++)
        if (nd->i[j].disc == ddisc && sp_streq(nd->i[j].key, "decl")) { in_cold = 1; break; }
      if (!in_cold) { nd->decl = (int)val; nd->himask |= NT_HI_DECL; nt->edits++; nt_note_edited(nt, id); return; }
    }
  }
  if (klen == 5 && memcmp(key, "depth", 5) == 0) {
    if (nd->himask & NT_HI_DEPTH) {
      if (val >= 0 && val <= 255) {
        if (nd->depth != (unsigned char)val) { nd->depth = (unsigned char)val; nt->edits++; nt_note_edited(nt, id); }
        return;
      }
      nd->himask &= (unsigned char)~NT_HI_DEPTH;
    } else if (val >= 0 && val <= 255) {
      int in_cold = 0;
      unsigned ddisc = SP_FIELD_DISC("depth", 5);
      for (int j = 0; j < nd->ni; j++)
        if (nd->i[j].disc == ddisc && sp_streq(nd->i[j].key, "depth")) { in_cold = 1; break; }
      if (!in_cold) { nd->depth = (unsigned char)val; nd->himask |= NT_HI_DEPTH; nt->edits++; nt_note_edited(nt, id); return; }
    }
  }
  if (klen == 5 && memcmp(key, "value", 5) == 0) {
    if (nd->himask & NT_HI_VALUE) {
      if (nd->hval != val) { nd->hval = val; nt->edits++; nt_note_edited(nt, id); nt_elab_touch(nt, id); }
      return;
    }
    if (!(nd->himask & NT_HI_FLAGS)) {
      nd->hval = val; nd->himask |= NT_HI_VALUE; nt->edits++; nt_note_edited(nt, id); nt_elab_touch(nt, id);
      return;
    }
  }
  if (klen == 5 && memcmp(key, "flags", 5) == 0) {
    if (nd->himask & NT_HI_FLAGS) {
      if (nd->hval != val) { nd->hval = val; nt->edits++; nt_note_edited(nt, id); nt_elab_touch(nt, id); }
      return;
    }
    if (!(nd->himask & NT_HI_VALUE)) {
      nd->hval = val; nd->himask |= NT_HI_FLAGS; nt->edits++; nt_note_edited(nt, id); nt_elab_touch(nt, id);
      return;
    }
  }
  int is_hook_cref = (klen == 9 && memcmp(key, "hook_cref", 9) == 0);
  int elab_key = nt_int_key_affects_elab(key, klen);
  unsigned disc = SP_FIELD_DISC(key, klen);
  for (int j = 0; j < nd->ni; j++)
    if (nd->i[j].disc == disc && sp_streq(nd->i[j].key, key)) {
      if (nd->i[j].val != val) {
        nd->i[j].val = val; nt->edits++; nt_note_edited(nt, id);
        if (is_hook_cref) nt->const_ver++;
        if (elab_key == 2) { nt->elab_ver++; nt->elab_touched = 1; }
        else if (elab_key) nt_elab_touch(nt, id);
      }
      return;
    }
  nt->edits++; nt_note_edited(nt, id);
  if (is_hook_cref) nt->const_ver++;
  if (elab_key == 2) { nt->elab_ver++; nt->elab_touched = 1; }
  else if (elab_key) nt_elab_touch(nt, id);
  node_add_int(nt, nd, key, klen, val);
}

static void set_ref_stored(NodeTable *nt, int id, const char *key, int child) {
  nt_sof_touch_ref(nt, id, child);
  SpNode *nd = (SpNode *)node_at(nt, id);
  if (!nd) return;
  if (nd->kind == NK_AssocNode) pm_flags_clear_up(nt, id, 1, NT_PMF_STALE_KWH);
  if (nt_is_const_ref_or_hdr_kind((NodeKind)nd->kind)) nt->const_ver++;
  int hs = nt_hot_ref_slot(key);
  if (hs >= 0) {
    if ((nd->rmask >> hs) & 1) {
      if (nd->href[hs] != child) {
        int was = nd->href[hs];
        nd->href[hs] = child;
        nt->edits++; nt_note_edited(nt, id);
        nt_parents_moved(nt, id, was, child);
      }
      nt_place(nt, id, child, 'r', nd->hpos[hs]);
      return;
    }
    int pos = nt_node_ref_count(nd);
    if (pos < 255) {
      nt_elab_touch(nt, id);
      if (child >= 0) nt_elab_touch(nt, child);
      nt->edits++; nt_note_edited(nt, id);
      nt_par_touch_edge(nt, id, child);
      nd->hpos[hs] = (unsigned char)pos;
      nd->href[hs] = child;
      nd->rmask |= (unsigned char)(1u << hs);
      nt_place(nt, id, child, 'r', pos);
      par_link(nt, id, child);
      return;
    }
  }
  size_t klen = strlen(key);
  unsigned disc = SP_FIELD_DISC(key, klen);
  for (int j = 0; j < nd->nr; j++)
    if (nd->r[j].disc == disc && sp_streq(nd->r[j].key, key)) {
      if (nd->r[j].ref != child) { int was = nd->r[j].ref; nd->r[j].ref = child; nt->edits++; nt_note_edited(nt, id); nt_parents_moved(nt, id, was, child); }
      int slot = j, nrefs = nt_node_ref_count(nd);
      for (int s = 0; s < nrefs; s++)
        if (nt_node_ref_locate(nd, s) == -(j + 1)) { slot = s; break; }
      nt_place(nt, id, child, 'r', slot);
      return;
    }
  nt_elab_touch(nt, id);
  if (child >= 0) nt_elab_touch(nt, child);
  nt->edits++; nt_note_edited(nt, id);
  nt_par_touch_edge(nt, id, child);
  node_add_ref(nt, nd, key, klen, child);
  nt_place(nt, id, child, 'r', nt_node_ref_count(nd) - 1);
  par_link(nt, id, child);
}
void nt_node_set_ref(NodeTable *nt, int id, const char *key, int child) {
  int off = nt_views_off(nt);
  set_ref_stored(nt, id, key, child);
  nt_views_on(nt, off);
}

int g_nt_ref_views = 0;

int nt_ref_view_push(NodeTable *nt, int id, const char *key, int val) {
  int slot = nt_hot_ref_slot(key);
  if (slot < 0) {
    fprintf(stderr, "spinel: internal error: view_push_ref requires a hot ref key (got %s)\n", key ? key : "(null)");
    exit(1);
  }
  SP_VEC_ENSURE(nt->ref_views, nt->ref_views_cap, nt->ref_views_n + 1, 8);
  int idx = nt->ref_views_n++;
  nt->ref_views[idx] = (NtRefView){ id, slot, val, -1, 0 };
  view_put(nt, &nt->ref_views[idx]);
  g_nt_ref_views++;
  return idx;
}

void nt_ref_view_pop(NodeTable *nt, int idx) {
  if (idx < 0 || nt->ref_views_n != idx + 1) {
    fprintf(stderr, "spinel: internal error: ref view popped out of order\n");
    exit(1);
  }
  view_take(nt, &nt->ref_views[idx]);
  nt->ref_views_n = idx;
  g_nt_ref_views--;
}

void nt_node_set_arr(NodeTable *nt, int id, const char *key, const int *ids, int n) {
  nt_elab_touch(nt, id);
  nt_sof_touch_ref(nt, id, -1);
  if (id >= 0 && id < nt->sof_mark && !nt->sof_touched)
    for (int e = 0; e < n; e++)
      if (ids[e] >= 0 && ids[e] < nt->count && nt_is_super_kind((NodeKind)nt->nodes[ids[e]].kind)) { nt->sof_touched = 1; break; }
  SpNode *nd = (SpNode *)node_at(nt, id);
  if (!nd) return;
  nd->pm_flags = 0;
  if (nd->kind == NK_KeywordHashNode) pm_flags_clear_up(nt, id, 1, NT_PMF_STALE_ARGS);
  else if (nd->kind == NK_InterpolatedStringNode) nt->pm_flags_stale |= NT_PMF_STALE_ISTR;
  nt->edits++; nt_note_edited(nt, id);
  nt_par_touch_arr(nt, id, ids, n);
  int *copy = NULL;
  if (n > 0) {
    copy = sp_xmalloc(sizeof(int) * (size_t)n);
    memcpy(copy, ids, sizeof(int) * (size_t)n);
  }
  unsigned tag = nt_hot_arr_tag(key);
  unsigned cur = NT_HARR_TAG(nd);
  int slot = 0, *was = NULL, wn = 0;
  if (tag && cur == tag) {
    was = nd->harr; wn = nd->harr_n;
    nd->harr = copy; nd->harr_n = n;
    slot = 0;
  } else {
    size_t klen = strlen(key);
    unsigned disc = SP_FIELD_DISC(key, klen);
    int j = 0;
    while (j < nd->na && (nd->a[j].disc != disc || !sp_streq(nd->a[j].key, key))) j++;
    if (j < nd->na) {
      was = nd->a[j].ids; wn = nd->a[j].n;
      nd->a[j].ids = copy; nd->a[j].n = n;
      slot = (cur ? 1 : 0) + j;
    } else {
      slot = node_add_arr(nt, nd, key, klen, copy, n);
    }
  }
  for (int e = 0; e < n; e++) nt_place(nt, id, copy[e], 'a', slot);
  par_relist(nt, id, was, wn, copy, n);
  free(was);
}

/* See node_table.h. */
void nt_arr_splice(NodeTable *nt, int id, const char *key, int pos, int del, const int *ins, int nins) {
  if (!nt || id < 0 || id >= nt->count) return;
  int bn = 0;
  const int *bb = nt_arr(nt, id, key, &bn);
  if (!bb) bn = 0;
  if (pos < 0 || pos > bn) pos = bn;
  if (del < 0) del = 0;
  if (del > bn - pos) del = bn - pos;
  if (nins < 0 || !ins) nins = 0;
  if (del == 0 && nins == 0) return;
  int nn = bn - del + nins;
  int sbuf[64];
  int *nb = nn <= 64 ? sbuf : sp_xmalloc(sizeof(int) * (size_t)nn);
  if (pos > 0) memcpy(nb, bb, sizeof(int) * (size_t)pos);
  if (nins > 0) memcpy(nb + pos, ins, sizeof(int) * (size_t)nins);
  int tail = bn - (pos + del);
  if (tail > 0) memcpy(nb + pos + nins, bb + pos + del, sizeof(int) * (size_t)tail);
  nt_node_set_arr(nt, id, key, nb, nn);
  if (nb != sbuf) free(nb);
}

/* See node_table.h. */
void nt_arr_replace(NodeTable *nt, int id, const char *key, int pos, int elem) {
  if (!nt || id < 0 || id >= nt->count || pos < 0) return;
  int bn = 0;
  (void)nt_arr(nt, id, key, &bn);
  if (pos >= bn) return;
  nt_arr_splice(nt, id, key, pos, 1, &elem, 1);
}

/* See node_table.h. */
int nt_paren_peel(NodeTable *nt, int n) {
  int un = nt_paren_single(nt, n);
  while (n != un) {
    int body = nt_ref(nt, n, "body"), cnt = 0, next = nt_arr(nt, body, "body", &cnt)[0];
    nt_node_set_arr(nt, body, "body", NULL, 0);
    nt_node_set_kind(nt, body, NK_NilNode);
    nt_node_set_ref(nt, n, "body", -1);
    nt_node_set_kind(nt, n, NK_NilNode);
    n = next;
  }
  return un;
}

/* See node_table.h. */
static void replace_child_stored(NodeTable *nt, int parent, int old, int with) {
  SpNode *nd = (SpNode *)node_at(nt, parent);
  if (!nd || old == with) return;
  if (nd->rmask)
    for (int k = 0; k < NT_HREF_COUNT; k++)
      if (((nd->rmask >> k) & 1) && nd->href[k] == old) nt_node_set_ref(nt, parent, NT_HREF_KEYS[k], with);
  for (int j = 0; j < nd->nr; j++)
    if (nd->r[j].ref == old) nt_node_set_ref(nt, parent, nd->r[j].key, with);
  unsigned htag = NT_HARR_TAG(nd);
  if (htag) {
    int n = nd->harr_n, hit = 0;
    for (int e = 0; e < n; e++) hit |= nd->harr[e] == old;
    if (hit) {
      int *ids = sp_xmalloc(sizeof(int) * (size_t)n);
      for (int e = 0; e < n; e++) ids[e] = nd->harr[e] == old ? with : nd->harr[e];
      nt_node_set_arr(nt, parent, NT_HARR_KEYS[htag], ids, n);
      free(ids);
    }
  }
  for (int j = 0; j < nd->na; j++) {
    int n = nd->a[j].n, hit = 0;
    for (int e = 0; e < n; e++) hit |= nd->a[j].ids[e] == old;
    if (!hit) continue;
    int *ids = sp_xmalloc(sizeof(int) * (size_t)n);
    for (int e = 0; e < n; e++) ids[e] = nd->a[j].ids[e] == old ? with : nd->a[j].ids[e];
    nt_node_set_arr(nt, parent, nd->a[j].key, ids, n);
    free(ids);
  }
}
void nt_replace_child(NodeTable *nt, int parent, int old, int with) {
  int off = nt_views_off(nt);
  replace_child_stored(nt, parent, old, with);
  nt_views_on(nt, off);
}

void nt_add_load_cands(NodeTable *nt, int node, const int *files, int n) {
  if (n <= 0 || !files) return;
  int *copy = sp_xmalloc(sizeof(int) * (size_t)n);
  memcpy(copy, files, sizeof(int) * (size_t)n);
  int lo = 0, hi = nt->nload_cands;
  if (hi > 0 && nt->load_cands[hi - 1].node < node) {
    lo = hi;
  } else {
    while (lo < hi) {
      int mid = lo + (hi - lo) / 2;
      if (nt->load_cands[mid].node < node) lo = mid + 1;
      else hi = mid;
    }
    if (lo < nt->nload_cands && nt->load_cands[lo].node == node) {
      free(nt->load_cands[lo].files);
      nt->load_cands[lo].files = copy;
      nt->load_cands[lo].n = n;
      return;
    }
  }
  SP_VEC_ENSURE(nt->load_cands, nt->cload_cands, nt->nload_cands + 1, 8);
  if (lo < nt->nload_cands)
    memmove(&nt->load_cands[lo + 1], &nt->load_cands[lo], sizeof *nt->load_cands * (size_t)(nt->nload_cands - lo));
  nt->load_cands[lo] = (LoadCands){ node, copy, n };
  nt->nload_cands++;
}

const int *nt_load_cands(const NodeTable *nt, int node, int *out_n) {
  int lo = 0, hi = nt->nload_cands;
  while (lo < hi) {
    int mid = lo + (hi - lo) / 2;
    if (nt->load_cands[mid].node < node) lo = mid + 1;
    else hi = mid;
  }
  if (lo < nt->nload_cands && nt->load_cands[lo].node == node) {
    if (out_n) *out_n = nt->load_cands[lo].n;
    return nt->load_cands[lo].files;
  }
  if (out_n) *out_n = 0;
  return NULL;
}

void nt_free(NodeTable *nt) {
  if (!nt) return;
  for (int k = 0; k < nt->count; k++) nt_free_node_fields(NULL, &nt->nodes[k]);
  free(nt->nodes);
  free(nt->edited);
  free(nt->low_ids);
  free(nt->elab_ids);
  free(nt->swaps);
  free(nt->sof_lit);
  free(nt->sof_ren);
  free(nt->watched);
  free(nt->pass_flags);
  free(nt->const_id);
  free(nt->dropped_targets);
  g_nt_ref_views -= nt->ref_views_n;
  free(nt->ref_views);
  nki_drop(nt);
  free(nt->kind_gen);
  free(nt->kind_join_ver);
  for (int i = 0; i < nt->nkind_retired; i++) free(nt->kind_retired[i]);
  free(nt->kind_retired);
  for (int i = 0; i < nt->nstr_retired; i++) free(nt->str_retired[i]);
  free(nt->str_retired);
  free(nt->kind_moved);
  free(nt->source_file);
  for (int k = 0; k < nt->nfiles; k++) free(nt->files[k]);
  free(nt->files);
  free(nt->file_defers);
  free(nt->file_tier);
  free(nt->file_roots);
  for (int i = 0; i < nt->nload_cands; i++) free(nt->load_cands[i].files);
  free(nt->load_cands);
  free(nt->aux);
  free(nt->counts);
  free(nt->par); free(nt->par_nref); free(nt->par_prev);
  for (int i = 0; i < nt->npar_old; i++) free(nt->par_old[i]);
  free(nt->par_old);
  for (int i = 0; i < NT_CACHE_COUNT; i++)
    if (nt->caches[i].ptr && nt->caches[i].free_fn) nt->caches[i].free_fn(nt->caches[i].ptr);
  for (int i = 0; i < nt->nsplits; i++) { free(nt->splits[i].buf); free(nt->splits[i].names); }
  free(nt->splits); free(nt->split_at);
  free(nt->build_scope);
  if (nt->slots) {
    for (int i = 0; i < nt->slots->n; i++) { free(nt->slots->slot[i]); free(nt->slots->written[i]); }
    free(nt->slots->slot); free(nt->slots->written); free(nt->slots->minted); free(nt->slots->hash); free(nt->slots);
  }
  free(nt->pm_sym_map);
  nt_sym_free(nt->syms);
  for (size_t i = 0; i < nt->bound_n; i++) { free(nt->bound_names[i].held); free(nt->bound_names[i].written); }
  free(nt->bound_names);
  free(nt->bound_slots);
  free(nt);
}

/* ---- accessors ---- */

void nt_put_file_defers(NodeTable *nt, int fid) {
  if (fid < 0) return;
  if (fid >= nt->nfile_defers) {
    SP_VEC_ENSURE(nt->file_defers, nt->cfile_defers, fid + 1, 8);
    for (int k = nt->nfile_defers; k <= fid; k++) nt->file_defers[k] = 0;
    nt->nfile_defers = fid + 1;
  }
  nt->file_defers[fid] = 1;
}
int nt_file_defers(const NodeTable *nt, int fid) {
  return nt && nt->file_defers && fid >= 0 && fid < nt->nfile_defers && nt->file_defers[fid];
}
void nt_put_file_tier(NodeTable *nt, int fid, int tier) {
  if (fid < 0) return;
  if (fid >= nt->nfile_tier) {
    SP_VEC_ENSURE(nt->file_tier, nt->cfile_tier, fid + 1, 8);
    for (int k = nt->nfile_tier; k <= fid; k++) nt->file_tier[k] = SP_LIB_NONE;
    nt->nfile_tier = fid + 1;
  }
  nt->file_tier[fid] = (unsigned char)tier;
}
int nt_file_tier(const NodeTable *nt, int fid) {
  return nt && nt->file_tier && fid >= 0 && fid < nt->nfile_tier ? nt->file_tier[fid] : SP_LIB_NONE;
}
const char *nt_file_path(const NodeTable *nt, int fid) {
  if (!nt || fid < 0 || fid >= nt->nfiles) return NULL;
  return nt->files[fid];
}

static const SpNode *node_at(const NodeTable *nt, int id) {
  if (id < 0 || id >= nt->count) return NULL;
  return &nt->nodes[id];
}

#ifdef SP_WORK_COUNT
unsigned long long g_nt_work = 0;
#endif
unsigned long long nt_work_now(void) {
#ifdef SP_WORK_COUNT
  return g_nt_work;
#else
  return 0;
#endif
}
void nt_work_step(const char *name, unsigned long long since) {
#ifdef SP_WORK_COUNT
  fprintf(stderr, "spinel-work-step: %s %llu\n", name, g_nt_work - since);
#else
  (void)name;
  (void)since;
#endif
}
/* The node ids of each kind, ascending (matching a forward `for id` scan),
   kept in the table (kind_ids): the analyze passes each scan the whole
   table filtering by node kind, dozens of times per fixpoint iteration, and
   this lets a pass walk only the nodes of the kind it cares about. Changes
   reach the index at the next ask, as one pass each:
   - a node appended since the last ask joins its kind's ids after the rest
     (desugar passes, the scope walk's clones), so they stay ascending;
   - a node retyped in place (nki_retyped) is noted, and the ask moves every
     noted node at once: each kind they leave or join is merged anew, so a
     pass that retypes nodes while it loops over a kind costs one merge per
     ask, not one per node;
   - a swap of two nodes exchanges the kinds of two ids: noted as two
     retypes, moved at the next ask as above;
   - a renumbering, which moves ids between kinds wholesale, and a table cut
     back below the nodes indexed rebuild the index.
   An id array an open NT_FOREACH_KIND loop may be reading is retired, not
   freed, until the table's last open loop closes: the loop reads the ids it
   began with. nt_kind is O(1) (cached per node). */
/* n ids copied or merged, as the scale test counts work (NT_WORK): a
   change that moved a kind's ids per retyped node shows as a ratio far
   above the program's growth */
static void nki_work(int n) {
#ifdef SP_WORK_COUNT
  g_nt_work += (unsigned long long)n;
#else
  (void)n;
#endif
}
static void nki_release(NodeTable *nt, int *p) {
  if (!p) return;
  if (nt->kind_live == 0) { free(p); return; }
  if (nt->nkind_retired == nt->ckind_retired) {
    int nc = nt->ckind_retired ? nt->ckind_retired * 2 : 8;
    int **np = (int **)realloc(nt->kind_retired, (size_t)nc * sizeof(int *));
    if (!np) return;   /* kept alive by the leak rather than freed under a reader */
    nt->kind_retired = np; nt->ckind_retired = nc;
  }
  nt->kind_retired[nt->nkind_retired++] = p;
}
void nt_kind_iter_open(const NodeTable *nt) { ((NodeTable *)nt)->kind_live++; }
void nt_kind_iter_close(NtKindIter *it) {
  NodeTable *nt = (NodeTable *)it->nt;
  if (--nt->kind_live > 0) return;
  for (int i = 0; i < nt->nkind_retired; i++) free(nt->kind_retired[i]);
  nt->nkind_retired = 0;
}
static void nki_drop(NodeTable *nt) {
  nt->kind_retype_ver++;
  nt->kind_drop_ver++;
  nt->lvw_ver++; nt->lvw_edit_ver++;
  nt->const_ver++;
  nt->lit_str_ver++;
  nt->nkind_moved = 0;
  if (nt->kind_gen)
    for (int k = 0; k < NK__COUNT; k++) nt->kind_gen[k]++;
  if (!nt->kind_ids) return;
  for (int k = 0; k < NK__COUNT; k++) nki_release(nt, nt->kind_ids[k]);
  free(nt->kind_ids); free(nt->kind_n); free(nt->kind_cap); free(nt->kind_dirty);
  nt->kind_ids = NULL; nt->kind_dirty = NULL; nt->kind_n = nt->kind_cap = NULL;
  nt->kind_count = 0;
}
/* Room for `need` of kind k's ids. A grown array is a copy: an open loop
   reads the old one, and an append in place is no harm to it, as it reads
   only the ids it began with. */
static void nki_grow(NodeTable *nt, int k, int need) {
  if (need <= nt->kind_cap[k]) return;
  int nc = nt->kind_cap[k] ? nt->kind_cap[k] : 8;
  while (nc < need) nc = nc <= INT_MAX / 2 ? nc * 2 : need;
  int *p = sp_xmalloc(sizeof(int) * (size_t)nc);
  if (nt->kind_n[k]) memcpy(p, nt->kind_ids[k], sizeof(int) * (size_t)nt->kind_n[k]);
  nki_work(nt->kind_n[k]);
  nki_release(nt, nt->kind_ids[k]);
  nt->kind_ids[k] = p;
  nt->kind_cap[k] = nc;
}
/* Node id was retyped in place (nt_node_set_type, nt_node_reset) and may
   be of another kind now. The node count, which is what tells an ask that
   nodes were added, did not change: a desugar that folds
   `RUBY_ENGINE == "spinel"` into a TrueNode appends nothing, and left
   listed as a CallNode, a later walk of the CallNodes was handed the
   TrueNode and read its absent name. Noted with the kind it had; the next
   ask moves it. */
static void nki_retyped(NodeTable *nt, int id, NodeKind was) {
  NodeKind now = nt_kind(nt, id);
  if (now != was) {
    nt->kind_retype_ver++;
    if (now >= 0 && now < NK__COUNT) {
      if (!nt->kind_join_ver) nt->kind_join_ver = (unsigned *)sp_xcalloc((size_t)NK__COUNT, sizeof(unsigned));
      nt->kind_join_ver[now]++;
    }
    if (id < nt->cref_mark) nt->par_ver++;
    if (nt_is_lvw_kind(was) || nt_is_lvw_kind(now)) nt_lvw_touch(nt, id);
    if (nt_is_const_ref_or_hdr_kind(was) || nt_is_const_ref_or_hdr_kind(now)) nt->const_ver++;
    if (nt_is_lit_str_kind(was) || nt_is_lit_str_kind(now)) nt->lit_str_ver++;
  }
  if (!nt->kind_ids || id >= nt->kind_count || now == was) return;
  SP_VEC_ENSURE(nt->kind_moved, nt->ckind_moved, nt->nkind_moved + 2, 64);
  nt->kind_moved[nt->nkind_moved++] = id;
  nt->kind_moved[nt->nkind_moved++] = (int)was;
  nt->kind_dirty[was] = nt->kind_dirty[now] = 1;
}
/* One noted retype: the node, the kind it is listed under, the kind it has
   now, and its place in the notes (a node retyped twice is listed under the
   kind its first note names) */
typedef struct { int id, was, now, seq; } NkiMove;
static int nki_move_cmp(const void *a, const void *b) {
  const NkiMove *x = a, *y = b;
  if (x->id != y->id) return x->id < y->id ? -1 : 1;
  return x->seq < y->seq ? -1 : x->seq > y->seq;
}
/* Every noted node from the kind it is listed under to the one it has:
   each kind a node leaves or joins is merged into a new array, its ids and
   the joiners in order, the leavers left out */
static void nki_apply_moves(NodeTable *nt) {
  int m = nt->nkind_moved / 2;
  nt->nkind_moved = 0;
  memset(nt->kind_dirty, 0, (size_t)NK__COUNT);
  NkiMove *mv = sp_xmalloc(sizeof(NkiMove) * (size_t)m);
  for (int i = 0; i < m; i++)
    mv[i] = (NkiMove){ nt->kind_moved[2 * i], nt->kind_moved[2 * i + 1], NK_NONE, i };
  qsort(mv, (size_t)m, sizeof(NkiMove), nki_move_cmp);
  unsigned char *hit = sp_xcalloc((size_t)NK__COUNT, 1);
  int u = 0, last = -1;
  for (int i = 0; i < m; i++) {
    if (mv[i].id == last) continue;   /* a later note of the same node */
    last = mv[i].id;
    mv[i].now = (int)nt_kind(nt, mv[i].id);
    if (mv[i].now == mv[i].was) continue;              /* retyped back */
    hit[mv[i].was] = hit[mv[i].now] = 1;
    mv[u++] = mv[i];
  }
  for (int k = 0; k < NK__COUNT; k++) {
    if (!hit[k]) continue;
    int *old = nt->kind_ids[k], on = nt->kind_n[k], i = 0, n = 0, cap = on + u > 8 ? on + u : 8;
    int *p = sp_xmalloc(sizeof(int) * (size_t)cap);
    for (int j = 0; j < u; j++) {
      if (mv[j].was != k && mv[j].now != k) continue;
      while (i < on && old[i] < mv[j].id) p[n++] = old[i++];
      if (mv[j].was == k) { if (i < on && old[i] == mv[j].id) i++; }
      else p[n++] = mv[j].id;
    }
    while (i < on) p[n++] = old[i++];
    nki_work(n);
    nki_release(nt, old);
    nt->kind_ids[k] = p; nt->kind_n[k] = n; nt->kind_cap[k] = cap;
    nt->kind_gen[k]++;
  }
  free(hit);
  free(mv);
}
/* The index brought up to the table: built afresh when there is none or
   the table was cut back, the noted retypes moved where kind k is of one,
   the nodes not indexed yet added to their kinds' ids */
static void nki_refresh(NodeTable *nt, NodeKind k0) {
  if (nt->kind_ids && nt->kind_count > nt->count) nki_drop(nt);
  if (!nt->kind_gen)
    nt->kind_gen = (unsigned *)sp_xcalloc((size_t)NK__COUNT, sizeof(unsigned));
  if (!nt->kind_ids) {
    nt->kind_ids = (int **)sp_xcalloc((size_t)NK__COUNT, sizeof(int *));
    nt->kind_n = (int *)sp_xcalloc((size_t)NK__COUNT, sizeof(int));
    nt->kind_cap = (int *)sp_xcalloc((size_t)NK__COUNT, sizeof(int));
    nt->kind_dirty = (unsigned char *)sp_xcalloc((size_t)NK__COUNT, 1);
    nt->kind_count = 0;
  }
  if (nt->kind_dirty[k0]) nki_apply_moves(nt);
  for (int id = nt->kind_count; id < nt->count; id++) {
    int k = (int)nt_kind(nt, id);
    nki_grow(nt, k, nt->kind_n[k] + 1);
    nt->kind_ids[k][nt->kind_n[k]++] = id;
    nt->kind_gen[k]++;
  }
  nt->kind_count = nt->count;
}
/* Exchange the contents of nodes a and b: what was node a is now numbered b,
   and the reverse. A desugar that must put a new node AHEAD of an existing
   one in node order (passes that fold by ascending id read it first) builds
   it at the end and swaps it into the earlier slot; the caller re-points the
   references to both. */
/* Rewrite decl fields under root(s) iteratively with a visited mark so each
   reachable node is rewritten at most once (safe on DAGs and nested scopes).
   If swap_both is set, swaps a <-> b simultaneously; otherwise maps a -> b
   and redirects edges matching redir_from to redir_to (for a scope swapped
   with a non-scope descendant whose old slot still appears in the subtree). */
static void decl_follow_walk(NodeTable *nt, int r1, int r2, int a, int b,
                             int swap_both, int redir_from, int redir_to) {
  nt_mark_begin(nt);
  unsigned gen = nt->clone_gen;
  int sbuf[64], *stk = sbuf, cap = 64, top = 0;
  int roots[2] = { r1, r2 };
  for (int r = 0; r < 2; r++) {
    int id = roots[r];
    if (id >= 0 && id < nt->count && nt->aux[id].mark != gen) {
      nt->aux[id].mark = gen;
      stk[top++] = id;
    }
  }
  while (top > 0) {
    int id = stk[--top];
    SpNode *nd = &nt->nodes[id];
    if (nd->himask & NT_HI_DECL) {
      if (nd->decl == a) nd->decl = b;
      else if (swap_both && nd->decl == b) nd->decl = a;
    }
    for (int j = 0; j < nd->ni; j++) {
      if (!strcmp(nd->i[j].key, "decl")) {
        if (nd->i[j].val == a) nd->i[j].val = b;
        else if (swap_both && nd->i[j].val == b) nd->i[j].val = a;
      }
    }
    int ch;
    for (NtChildIter it = nt_children(nt, id); nt_child_next(nt, &it, &ch); ) {
      if (redir_from >= 0 && ch == redir_from) ch = redir_to;
      if (ch < 0 || ch >= nt->count || nt->aux[ch].mark == gen) continue;
      nt->aux[ch].mark = gen;
      if (top == cap) {
        int ncap = cap * 2;
        if (stk == sbuf) {
          stk = (int *)sp_xmalloc(sizeof(int) * (size_t)ncap);
          memcpy(stk, sbuf, sizeof(int) * (size_t)top);
        } else {
          stk = (int *)sp_xrealloc(stk, sizeof(int) * (size_t)ncap);
        }
        cap = ncap;
      }
      stk[top++] = ch;
    }
  }
  if (stk != sbuf) free(stk);
}
static int nt_is_decl_scope(NodeKind k) {
  return k == NK_ProgramNode || k == NK_DefNode || k == NK_BlockNode || k == NK_LambdaNode || k == NK_ClassNode ||
         k == NK_ModuleNode || k == NK_SingletonClassNode;
}
/* The parent map after a and b trade what they hold (ids: each child of the two, once): a child only one of them held
   is the other's now. One with another parent too, or a parent-child pair among a and b, drops the map. */
static void par_trade(NodeTable *nt, int a, int b) {
  int ids[2][64], n[2];
  for (int s = 0; s < 2; s++) {
    n[s] = 0;
    int ch;
    for (NtChildIter it = nt_children(nt, s ? b : a); nt_child_next(nt, &it, &ch); ) {
      if (ch < 0 || ch >= nt->count) continue;
      if (ch == a || ch == b || n[s] == 64 || nt->par_nref[ch] != 1) { par_drop(nt); return; }
      ids[s][n[s]++] = ch;
    }
  }
  for (int s = 0; s < 2; s++) for (int k = 0; k < n[s]; k++) nt->par[ids[s][k]] = s ? a : b;
}
static int load_cands_cmp(const void *x, const void *y) {
  int a = ((const LoadCands *)x)->node, b = ((const LoadCands *)y)->node;
  return (a > b) - (a < b);
}
void nt_swap_watch(NodeTable *nt) { nt->nswaps = nt->nswap_events = 0; nt->swaps_over = 0; }
/* The (child, old parent, new parent) triples a swap of a and b makes, for
   nt_swap_watch's holder: a child one of them held is the other's after. A
   holder's map names one parent of a child; the one that moved follows. With
   a and b among the children, or past the log's end, the log cannot say, and
   the holder rebuilds. */
static void swap_log(NodeTable *nt, int a, int b) {
  if (nt->swaps_over) return;
  nt->nswap_events++;
  for (int s = 0; s < 2; s++) {
    int from = s ? b : a, to = s ? a : b, ch;
    for (NtChildIter it = nt_children(nt, from); nt_child_next(nt, &it, &ch); ) {
      if (ch < 0 || ch >= nt->count) continue;
      if (ch == a || ch == b) { nt->swaps_over = 2; return; }
      if (nt->nswaps >= NT_SWAP_MAX) { nt->swaps_over = 3; return; }
      if (!nt->swaps) nt->swaps = sp_xmalloc(sizeof(int) * 3 * NT_SWAP_MAX);
      nt->swaps[3 * nt->nswaps] = ch;
      nt->swaps[3 * nt->nswaps + 1] = from;
      nt->swaps[3 * nt->nswaps + 2] = to;
      nt->nswaps++;
    }
  }
}
void nt_swap_nodes(NodeTable *nt, int a, int b) {
  if (a < 0 || b < 0 || a >= nt->count || b >= nt->count || a == b) return;
  if (nt_is_lvw_kind(nt_kind(nt, a)) || nt_is_lvw_kind(nt_kind(nt, b))) {
    nt->lvw_low_ver++; nt->lvw_ver++;
    if (a < nt->lvw_edit_mark || b < nt->lvw_edit_mark) nt->lvw_edit_ver++;
  }
  swap_log(nt, a, b);
  if (nt->par) par_trade(nt, a, b);
  SpNode t = nt->nodes[a];
  nt->nodes[a] = nt->nodes[b];
  nt->nodes[b] = t;
  if (nt->pass_flags) {
    int hi = a > b ? a : b;
    nt_pass_flags_ensure(nt, hi + 1);
    uint64_t pf = nt->pass_flags[a];
    nt->pass_flags[a] = nt->pass_flags[b];
    nt->pass_flags[b] = pf;
  }
  if (nt->const_id) {
    int hi = a > b ? a : b;
    nt_const_id_ensure(nt, hi + 1);
    int cid = nt->const_id[a];
    nt->const_id[a] = nt->const_id[b];
    nt->const_id[b] = cid;
  }
  /* nt->aux stays slot-indexed (tracks orig_lo-partitioned append origins). */
  if (nt->split_at && (a < nt->nsplit_at || b < nt->nsplit_at)) {
    int hi = a > b ? a : b;
    if (hi >= nt->nsplit_at) {
      int old = nt->nsplit_at;
      SP_VEC_ENSURE(nt->split_at, nt->nsplit_at, hi + 1, 16);
      memset(nt->split_at + old, 0, (size_t)(nt->nsplit_at - old) * sizeof *nt->split_at);
    }
    int sa = nt->split_at[a];
    nt->split_at[a] = nt->split_at[b];
    nt->split_at[b] = sa;
  }
  for (int i = 0; i < nt->ndropped_targets; i++) {
    if (nt->dropped_targets[i] == a) nt->dropped_targets[i] = b;
    else if (nt->dropped_targets[i] == b) nt->dropped_targets[i] = a;
  }
  if (nt->nload_cands) {
    int moved = 0;
    for (int i = 0; i < nt->nload_cands; i++) {
      if (nt->load_cands[i].node == a) { nt->load_cands[i].node = b; moved = 1; }
      else if (nt->load_cands[i].node == b) { nt->load_cands[i].node = a; moved = 1; }
    }
    if (moved && nt->nload_cands > 1) qsort(nt->load_cands, (size_t)nt->nload_cands, sizeof *nt->load_cands, load_cands_cmp);
  }
  if (nt->nodes[a].kind != nt->nodes[b].kind) {
    pm_flags_on_retype(nt, a, (NodeKind)nt->nodes[b].kind, (NodeKind)nt->nodes[a].kind);
    pm_flags_on_retype(nt, b, (NodeKind)nt->nodes[a].kind, (NodeKind)nt->nodes[b].kind);
  }
  /* a scope that moved is the declaration its locals name by its new number */
  int b_scope = nt_is_decl_scope(nt_kind(nt, b)), a_scope = nt_is_decl_scope(nt_kind(nt, a));
  if (b_scope && a_scope) {
    decl_follow_walk(nt, b, a, a, b, 1, -1, -1);
  } else if (b_scope) {
    decl_follow_walk(nt, b, -1, a, b, 0, b, a);
  } else if (a_scope) {
    decl_follow_walk(nt, a, -1, b, a, 0, a, b);
  }
  nt->par_ver++;
  nt->const_ver++;
  nt->version++; nt->edits++; nt_note_edited(nt, a); nt_note_edited(nt, b);
  nt_low_touch(nt, a); nt_low_touch(nt, b);
  /* (the two slots keep their places in the tree and exchange what they hold: each is an edited node of the
     load record, and so is each child, whose parent changed; the record's incremental update re-derives them in
     place or, where it cannot, walks) */
  nt_elab_touch(nt, a); nt_elab_touch(nt, b);
  for (int s = 0; s < 2; s++) {
    int ch;
    for (NtChildIter it = nt_children(nt, s ? b : a); nt_child_next(nt, &it, &ch); ) nt_elab_touch(nt, ch);
  }
  nt_sof_touch(nt, a); nt_sof_touch(nt, b);
  /* The kind index lists ids by kind: the two numbers exchanged kinds, which
     is noted as two retypes (nki_retyped) for the index to move at its next
     question. Dropping the index here had a pass that moves a call into a
     fresh node per site (fwd_move_call) rebuild it, a walk of every node of
     the program, once per site. The counters a drop moves still move: a
     swap renumbers, which the caches keyed on them rebuild for; the index
     of local writes moves for a swap of a write (above), the only swap
     that renumbers what it lists. */
  nt->kind_retype_ver++; nt->kind_drop_ver++;
  nt->const_ver++; nt->lit_str_ver++;
  if (nt->nodes[a].kind != nt->nodes[b].kind) {
    nki_retyped(nt, a, (NodeKind)nt->nodes[b].kind);
    nki_retyped(nt, b, (NodeKind)nt->nodes[a].kind);
  } else if (nt->kind_gen && nt->nodes[a].kind >= 0 && nt->nodes[a].kind < NK__COUNT) {
    nt->kind_gen[nt->nodes[a].kind]++;   /* (the list stands; what two of its ids hold was exchanged) */
  }
}

/* Return the ids of nodes of kind `k` (ascending), writing the count to *count.
   The returned pointer is valid until the table next changes, and while an
   NT_FOREACH_KIND loop is open. */
const int *nt_nodes_of_kind(const NodeTable *nt, NodeKind k, int *count) {
  if (k < 0 || k >= NK__COUNT) { *count = 0; return NULL; }
  NodeTable *w = (NodeTable *)nt;   /* the index is the table's cache */
  if (!w->kind_ids || w->kind_count != w->count || w->kind_dirty[k]) nki_refresh(w, k);
  *count = w->kind_n[k];
  return w->kind_ids[k];
}

unsigned nt_kind_gen(const NodeTable *nt, NodeKind k) {
  if (k < 0 || k >= NK__COUNT) return 0;
  NodeTable *w = (NodeTable *)nt;
  if (!w->kind_ids || w->kind_count != w->count || w->kind_dirty[k]) nki_refresh(w, k);
  return w->kind_gen[k];
}


int nt_set_str(NodeTable *nt, int id, const char *key, const char *val) {
  SpNode *nd = (SpNode *)node_at(nt, id);
  if (!nd) return 0;
  size_t vlen = strlen(val);
  if (nt_is_name_key(key)) {
    if (!nd->name_sym) return 0;
    if (nt->const_id && id < nt->const_id_cap) nt->const_id[id] = 0;
    SpSymId sym = nt_sym_intern(nt, val, vlen);
    nt_sof_touch_rename(nt, id, nd->name_sym, sym);
    nd->name_sym = sym;
  } else {
    int found = -1;
    for (int j = 0; j < nd->ns; j++) {
      if (sp_streq(nd->s[j].key, key)) { found = j; break; }
    }
    if (found < 0) return 0;
    nt_sof_touch_str(nt, id, key);
    if (!nd->s[found].pooled) nt_retire(nt, nd->s[found].val);
    nd->s[found].val = nt_val_alloc(nt, val, vlen, &nd->s[found].pooled);
    nd->s[found].val_len = vlen;
  }
  if (vlen == 16 && memcmp(val, "__cext_extension", 16) == 0) nt->has_cext_decls = 1;
  nt->version++; nt->edits++; nt_note_edited(nt, id);
  if (nt_is_lvw_kind(nt_kind(nt, id))) nt_lvw_touch(nt, id);
  if (nt_is_const_ref_or_hdr_kind(nt_kind(nt, id))) nt->const_ver++;
  if (nt_is_lit_str_kind(nt_kind(nt, id))) nt->lit_str_ver++;
  nt_low_touch(nt, id);
  if (nt_str_key_affects_elab(nt_kind(nt, id), key, strlen(key))) nt_elab_touch(nt, id);
  return 1;
}





void nt_build_scope_push(NodeTable *nt, int id) {
  SP_VEC_ENSURE(nt->build_scope, nt->cbuild_scope, nt->nbuild_scope + 1, 64);
  nt->build_scope[nt->nbuild_scope++] = id;
}
void nt_build_scope_pop(NodeTable *nt) { nt->nbuild_scope--; }
int nt_build_scope_at(const NodeTable *nt, int depth) {
  int at = nt->nbuild_scope - 1 - depth;
  return at >= 0 ? nt->build_scope[at] : -1;
}
static unsigned slot_hash(const char *s) { return sp_strhash(s); }
static int slot_find(const struct NtSlots *t, const char *name) {
  if (!t || !t->hcap) return -1;
  for (unsigned i = slot_hash(name) & (unsigned)(t->hcap - 1); t->hash[i]; i = (i + 1) & (unsigned)(t->hcap - 1))
    if (!strcmp(t->slot[t->hash[i] - 1], name)) return t->hash[i] - 1;
  return -1;
}
static void slot_record(NodeTable *nt, const char *slot, const char *written, int minted) {
  if (!nt->slots) nt->slots = sp_xcalloc(1, sizeof *nt->slots);
  struct NtSlots *t = nt->slots;
  if (slot_find(t, slot) >= 0) return;
  if (t->n == t->cap) {
    if (t->cap > INT_MAX / 2) nt_oom();
    t->cap = t->cap ? 2 * t->cap : 64;
    t->slot = sp_xrealloc(t->slot, (size_t)t->cap * sizeof *t->slot);
    t->written = sp_xrealloc(t->written, (size_t)t->cap * sizeof *t->written);
    t->minted = sp_xrealloc(t->minted, (size_t)t->cap);
  }
  if (2 * (t->n + 1) > t->hcap) {
    if (t->hcap > INT_MAX / 2) nt_oom();
    free(t->hash);
    t->hcap = t->hcap ? 2 * t->hcap : 128;
    t->hash = sp_xcalloc((size_t)t->hcap, sizeof *t->hash);
    for (int j = 0; j < t->n; j++) {
      unsigned i = slot_hash(t->slot[j]) & (unsigned)(t->hcap - 1);
      while (t->hash[i]) i = (i + 1) & (unsigned)(t->hcap - 1);
      t->hash[i] = j + 1;
    }
  }
  t->slot[t->n] = dup_n(slot, strlen(slot));
  t->written[t->n] = dup_n(written, strlen(written));
  t->minted[t->n] = (unsigned char)minted;
  unsigned i = slot_hash(slot) & (unsigned)(t->hcap - 1);
  while (t->hash[i]) i = (i + 1) & (unsigned)(t->hcap - 1);
  t->hash[i] = ++t->n;
}
const char *nt_slot_name(NodeTable *nt, const char *written, const char *tag) {
  size_t n = strlen(written) + strlen(tag) + 24;
  char *r = sp_xmalloc(n);
  snprintf(r, n, "B%zu_%s_%s", strlen(tag), tag, written);
  slot_record(nt, r, written, 1);
  int i = slot_find(nt->slots, r);
  free(r);
  return nt->slots->slot[i];
}
const char *nt_slot_written(const NodeTable *nt, const char *name) {
  int i = slot_find(nt->slots, name);
  return i >= 0 ? nt->slots->written[i] : NULL;
}
int nt_slot_minted(const NodeTable *nt, const char *name) {
  int i = slot_find(nt->slots, name);
  return i >= 0 && nt->slots->minted[i];
}
void nt_set_local_name(NodeTable *nt, int id, const char *name) {
  const char *w = nt_wname(nt, id);
  if (!nt_str(nt, id, "wname")) {
    char *was = dup_n(w, strlen(w));
    nt_node_set_str(nt, id, "wname", was);
    free(was);
    w = nt_str(nt, id, "wname");
  }
  if (strcmp(w, name)) slot_record(nt, name, w, 0);
  nt_node_set_str(nt, id, "name", name);
}
void nt_decl_in(NodeTable *nt, int id, int scope) {
  const char *nm = nt_str(nt, id, "name"), *w = nm ? nt_slot_written(nt, nm) : NULL;
  nt_node_set_int(nt, id, "decl", scope);
  if (w && !nt_str(nt, id, "wname")) nt_node_set_str(nt, id, "wname", w);
}
void nt_local_facts_from(NodeTable *nt, int id, int model) {
  const char *w = nt_wname(nt, model);
  if (w) nt_node_set_str(nt, id, "wname", w);
  nt_node_set_int(nt, id, "decl", nt_int(nt, model, "decl", -1));
}
int nt_new_local_of(NodeTable *nt, const char *type, int model) {
  int id = nt_new_node(nt, type);
  if (id < 0) return id;
  const char *nm = nt_str(nt, model, "name");
  if (nm) nt_node_set_str(nt, id, "name", nm);
  nt_local_facts_from(nt, id, model);
  return id;
}
const char *nt_scope_slot_of(const NodeTable *nt, int scope, const char *written) {
  int n = 0;
  const char *const *ls = nt_scope_locals(nt, scope, &n);
  for (int i = 0; i < n; i++) {
    const char *w = nt_slot_written(nt, ls[i]);
    if (sp_streq(w ? w : ls[i], written)) return ls[i];
  }
  return NULL;
}

void nt_rekey_scope(NodeTable *nt, int id, int from, int to) {
  if (id < 0 || id >= nt->count) return;
  if (id == from) {   /* the scope's own `locals` list, in the written names; it is a frame root now */
    nt_node_set_int(nt, id, "frame_root", 1);
    int n = 0;
    const char *const *ls = nt_scope_locals(nt, id, &n);
    if (n > 0) {
      const char **out = sp_xmalloc((size_t)n * sizeof *out);
      for (int i = 0; i < n; i++) {
        const char *w = nt_slot_minted(nt, ls[i]) ? nt_slot_written(nt, ls[i]) : NULL;
        out[i] = w ? w : ls[i];
      }
      nt_scope_locals_set(nt, id, out, n);
      free(out);
    }
  }
  if (nt_int(nt, id, "decl", -1) == from && nt_str(nt, id, "name")) {
    /* a slot a pass invented for it (a repeated `_a`'s, a reassigned parameter's) is not renamed */
    const char *nm = nt_str(nt, id, "name"), *w = nt_wname(nt, id);
    if (nt_slot_minted(nt, nm)) nt_node_set_str(nt, id, "name", w);
    nt_node_set_int(nt, id, "decl", to);
  }
  for (int i = 0; i < nt_num_refs(nt, id); i++) nt_rekey_scope(nt, nt_ref_at(nt, id, i), from, to);
  for (int i = 0; i < nt_num_arrs(nt, id); i++) {
    int n = 0; const int *ids = nt_arr_at(nt, id, i, &n);
    for (int j = 0; j < n; j++) nt_rekey_scope(nt, ids[j], from, to);
  }
}

/* the family of a literal range end that compares with its kin: 1 a number,
   2 a String, 3 a Symbol; 0 for any other node */
static int nt_range_end_family(const NodeTable *nt, int e) {
  switch (nt_kind(nt, e)) {
  case NK_IntegerNode: case NK_FloatNode: case NK_RationalNode: return 1;
  case NK_StringNode: return 2;
  case NK_SymbolNode: return 3;
  default: return 0;
  }
}
/* See node_table.h. */
int nt_range_lit_builds(const NodeTable *nt, int id) {
  int l = nt_ref(nt, id, "left"), r = nt_ref(nt, id, "right");
  if (l < 0 || r < 0 || nt_kind(nt, l) == NK_NilNode || nt_kind(nt, r) == NK_NilNode) return 1;
  int f = nt_range_end_family(nt, l);
  return f != 0 && f == nt_range_end_family(nt, r);
}
/* A condition's predicate as a constant: 1 always truthy, 0 always falsy,
   -1 a value known only when it runs. Only a literal folds: true and the
   other non-nil literals, false and nil; parentheses around one statement
   are the statement's, `()` is nil, and `(a; b)` is not folded. */
int nt_pred_const(const NodeTable *nt, int pred) {
  int p = pred >= 0 ? nt_paren_single(nt, pred) : -1;
  if (p < 0) return -1;
  switch (nt_kind(nt, p)) {
    case NK_ParenthesesNode: {   /* not one statement: none, or several */
      int body = nt_ref(nt, p, "body"), n = 0;
      if (body >= 0) nt_arr(nt, body, "body", &n);
      return n == 0 ? 0 : -1;
    }
    case NK_FalseNode: case NK_NilNode: return 0;
    case NK_TrueNode: case NK_IntegerNode: case NK_FloatNode: case NK_StringNode: case NK_SymbolNode:
    case NK_ArrayNode: case NK_HashNode: case NK_RegularExpressionNode:
      return 1;
    default: return -1;
  }
}

const char *nt_content(const NodeTable *nt, int id) {
  const SpNode *nd = node_at(nt, id);
  if (!nd || !nd->ns) return NULL;
  return nt_str_cold(nd, NT_CONTENT_KEY, SP_FIELD_DISC(NT_CONTENT_KEY, NT_CONTENT_KEY_LEN));
}

/* Does any node under root have kind k? Descends every ref and array field. */
typedef struct { int id, depth; } NtWalkItem;

int nt_walk_preorder(const NodeTable *nt, int root, NtWalkFn fn, void *ud) {
  if (!nt || root < 0 || root >= nt->count) return 0;
  NtWalkItem sbuf[64];
  NtWalkItem *stk = sbuf;
  int top = 0, cap = 64;
  stk[top++] = (NtWalkItem){ root, 0 };
  int stopped = 0;
  while (top > 0) {
    NtWalkItem cur = stk[--top];
    if (cur.id < 0 || cur.id >= nt->count) continue;
    NtWalkAction act = fn(nt, cur.id, cur.depth, ud);
    if (act == NT_WALK_STOP) { stopped = 1; break; }
    if (act == NT_WALK_SKIP) continue;
    const SpNode *nd = &nt->nodes[cur.id];
    int nrefs = nt_node_ref_count(nd);
    int need = nrefs + (NT_HARR_TAG(nd) ? nd->harr_n : 0);
    for (int i = 0; i < nd->na; i++) need += nd->a[i].n;
    if (need == 0) continue;
    if (top + need > cap) {
      int ncap = cap;
      while (ncap < top + need) ncap = ncap <= INT_MAX / 2 ? ncap * 2 : top + need;
      if (stk == sbuf) {
        stk = sp_xmalloc((size_t)ncap * sizeof *stk);
        memcpy(stk, sbuf, (size_t)top * sizeof *stk);
      } else {
        stk = sp_xrealloc(stk, (size_t)ncap * sizeof *stk);
      }
      cap = ncap;
    }
    int ndepth = cur.depth + 1;
    for (int i = nd->na - 1; i >= 0; i--) {
      const int *ids = nd->a[i].ids;
      for (int j = nd->a[i].n - 1; j >= 0; j--) {
        if (ids[j] >= 0) stk[top++] = (NtWalkItem){ ids[j], ndepth };
      }
    }
    if (NT_HARR_TAG(nd)) {
      const int *ids = nd->harr;
      for (int j = nd->harr_n - 1; j >= 0; j--) {
        if (ids[j] >= 0) stk[top++] = (NtWalkItem){ ids[j], ndepth };
      }
    }
    for (int i = nrefs - 1; i >= 0; i--) {
      int loc = nt_node_ref_locate(nd, i);
      int ch = loc >= 0 ? nd->href[loc] : nd->r[-loc - 1].ref;
      if (ch >= 0) stk[top++] = (NtWalkItem){ ch, ndepth };
    }
  }
  if (stk != sbuf) free(stk);
  return stopped;
}

static NtWalkAction nt_has_kind_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  return nt_kind(nt, id) == *(const NodeKind *)ud ? NT_WALK_STOP : NT_WALK_CONTINUE;
}
int nt_subtree_has_kind(const NodeTable *nt, int root, NodeKind k) {
  return nt_walk_preorder(nt, root, nt_has_kind_cb, &k);
}
typedef struct { const NodeKind *ks; int nk; } NtKindSet;
static NtWalkAction nt_has_any_kind_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  const NtKindSet *s = (const NtKindSet *)ud;
  NodeKind k = nt_kind(nt, id);
  for (int i = 0; i < s->nk; i++) if (k == s->ks[i]) return NT_WALK_STOP;
  return NT_WALK_CONTINUE;
}
int nt_subtree_has_any_kind(const NodeTable *nt, int root, const NodeKind *ks, int nk) {
  NtKindSet s = { ks, nk };
  return nt_walk_preorder(nt, root, nt_has_any_kind_cb, &s);
}
static NtWalkAction nt_contains_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)nt; (void)depth;
  return id == *(const int *)ud ? NT_WALK_STOP : NT_WALK_CONTINUE;
}
int nt_subtree_contains(const NodeTable *nt, int root, int target) {
  if (target < 0) return 0;
  return nt_walk_preorder(nt, root, nt_contains_cb, &target);
}

static NtWalkAction nt_super_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth; (void)ud;
  return nt_is_super_kind(nt_kind(nt, id)) ? NT_WALK_STOP : NT_WALK_CONTINUE;
}
int nt_subtree_has_super(const NodeTable *nt, int root) {
  return nt_walk_preorder(nt, root, nt_super_cb, NULL);
}
int nt_subtree_has_name(const NodeTable *nt, int root, const char *name) {
  const char *nm = nt_str(nt, root, "name");
  if (nm && sp_streq(nm, name)) return 1;
  int ch;
  for (NtChildIter it = nt_children(nt, root); nt_child_next(nt, &it, &ch);) if (nt_subtree_has_name(nt, ch, name)) return 1;
  return 0;
}
void nt_subtree_mark(const NodeTable *nt, int root, unsigned char *mark) {
  if (root < 0 || root >= nt->count || mark[root]) return;
  mark[root] = 1;
  int ch;
  for (NtChildIter it = nt_children(nt, root); nt_child_next(nt, &it, &ch);) nt_subtree_mark(nt, ch, mark);
}
const char *nt_const_write_name(const NodeTable *nt, int id) {
  switch (nt_kind(nt, id)) {
    case NK_ConstantWriteNode: case NK_ConstantOrWriteNode: case NK_ConstantAndWriteNode:
    case NK_ConstantOperatorWriteNode: case NK_ConstantTargetNode: case NK_ConstantPathTargetNode:
      return nt_str(nt, id, "name");
    case NK_ConstantPathWriteNode: case NK_ConstantPathOrWriteNode: case NK_ConstantPathAndWriteNode:
    case NK_ConstantPathOperatorWriteNode:
      return nt_str(nt, nt_ref(nt, id, "target"), "name");
    default: return NULL;
  }
}
int nt_in_top_or_class_body(const NodeTable *nt, const int *par, int id) {
  while (id >= 0 && id < nt->count) {
    int st = par[id], up = st >= 0 ? par[st] : -1;
    if (up < 0 || nt_kind(nt, st) != NK_StatementsNode) return 0;
    if (nt_kind(nt, up) == NK_ProgramNode) return 1;
    if (!nt_is_class_or_mod_kind(nt_kind(nt, up)) || nt_ref(nt, up, "body") != st) return 0;
    id = up;
  }
  return 0;
}
const char *nt_ref_key_at(const NodeTable *nt, int id, int i) {
  const SpNode *nd = node_at(nt, id);
  if (!nd || i < 0 || i >= nt_node_ref_count(nd)) return NULL;
  int loc = nt_node_ref_locate(nd, i);
  return loc >= 0 ? NT_HREF_KEYS[loc] : nd->r[-loc - 1].key;
}
void nt_set_ref_at(NodeTable *nt, int id, int i, int child) {
  nt_sof_touch_ref(nt, id, child);
  SpNode *nd = (SpNode *)node_at(nt, id);
  if (!nd || i < 0 || i >= nt_node_ref_count(nd)) return;
  if (nt_is_const_ref_or_hdr_kind((NodeKind)nd->kind)) nt->const_ver++;
  int loc = nt_node_ref_locate(nd, i);
  int *slot = loc >= 0 ? &nd->href[loc] : &nd->r[-loc - 1].ref;
  int was = *slot;
  if (was == child) return;
  nt_elab_touch(nt, id);
  if (nd->kind == NK_AssocNode) pm_flags_clear_up(nt, id, 1, NT_PMF_STALE_KWH);
  if (nt_is_const_ref_or_hdr_kind((NodeKind)nd->kind)) nt->const_ver++;
  *slot = child;
  nt->edits++; nt_note_edited(nt, id);
  nt_parents_moved(nt, id, was, child);
}
void nt_copy_strs(NodeTable *nt, int dst_id, int src_id) {
  if (dst_id == src_id || dst_id < 0 || dst_id >= nt->count || src_id < 0 || src_id >= nt->count) return;
  SpSymId nsym = nt->nodes[src_id].name_sym;
  if (nsym) nt_node_set_name_sym(nt, dst_id, nsym);
  int ns = (int)nt->nodes[src_id].ns;
  for (int j = 0; j < ns; j++) {
    const SpStrField *sf = &nt->nodes[src_id].s[j];
    node_set_str_len(nt, dst_id, sf->key, sf->val, sf->val_len);
  }
}
void nt_copy_ints(NodeTable *nt, int dst_id, int src_id) {
  if (dst_id == src_id || dst_id < 0 || dst_id >= nt->count || src_id < 0 || src_id >= nt->count) return;
  const SpNode *src = &nt->nodes[src_id];
  for (int k = 0; k < 4; k++) if ((src->posmask >> k) & 1) nt_node_set_int(nt, dst_id, NT_POS_KEYS[k], src->pos[k]);
  for (int k = 0; k < NT_CF_COUNT; k++) if ((src->cmask >> k) & 1) nt_node_set_int(nt, dst_id, NT_CFLAG_KEYS[k], (src->cflags >> k) & 1);
  if (src->himask & NT_HI_DECL) nt_node_set_int(nt, dst_id, "decl", src->decl);
  if (src->himask & NT_HI_DEPTH) nt_node_set_int(nt, dst_id, "depth", src->depth);
  if (src->himask & NT_HI_VALUE) nt_node_set_int(nt, dst_id, "value", src->hval);
  if (src->himask & NT_HI_FLAGS) nt_node_set_int(nt, dst_id, "flags", src->hval);
  for (int j = 0; j < (int)src->ni; j++) nt_node_set_int(nt, dst_id, src->i[j].key, src->i[j].val);
}
int nt_nodes_equal(const NodeTable *nt, int a, int b) {
  if (a < 0 || b < 0) return a == b;
  if (a >= nt->count || b >= nt->count) return 0;
  if (a == b) return 1;
  const SpNode *x = &nt->nodes[a], *y = &nt->nodes[b];
  int nra = nt_num_refs(nt, a), nrb = nt_num_refs(nt, b);
  int naa = nt_num_arrs(nt, a), nab = nt_num_arrs(nt, b);
  uint64_t pfa = nt->pass_flags && a < nt->pass_flags_cap ? nt->pass_flags[a] : 0;
  uint64_t pfb = nt->pass_flags && b < nt->pass_flags_cap ? nt->pass_flags[b] : 0;
  if (x->kind != y->kind || x->ns != y->ns || x->ni != y->ni || x->posmask != y->posmask || nra != nrb ||
      naa != nab || x->name_sym != y->name_sym || x->cflags != y->cflags || x->cmask != y->cmask ||
      pfa != pfb || x->himask != y->himask ||
      ((x->himask & NT_HI_DECL) && x->decl != y->decl) ||
      ((x->himask & NT_HI_DEPTH) && x->depth != y->depth) ||
      ((x->himask & (NT_HI_VALUE | NT_HI_FLAGS)) && x->hval != y->hval)) return 0;
  for (int j = 0; j < (int)x->ns; j++)
    if (strcmp(x->s[j].key, y->s[j].key) || x->s[j].val_len != y->s[j].val_len ||
        (x->s[j].val_len && memcmp(x->s[j].val, y->s[j].val, x->s[j].val_len))) return 0;
  for (int j = 0; j < (int)x->ni; j++)
    if (strcmp(x->i[j].key, y->i[j].key) || (strncmp(x->i[j].key, "node_", 5) && x->i[j].val != y->i[j].val)) return 0;
  for (int j = 0; j < nra; j++)
    if (strcmp(nt_ref_key_at(nt, a, j), nt_ref_key_at(nt, b, j)) || !nt_nodes_equal(nt, nt_ref_at(nt, a, j), nt_ref_at(nt, b, j))) return 0;
  for (int j = 0; j < naa; j++) {
    int xn = 0, yn = 0;
    const int *xa = nt_arr_at(nt, a, j, &xn), *ya = nt_arr_at(nt, b, j, &yn);
    if (strcmp(nt_arr_key_at(nt, a, j), nt_arr_key_at(nt, b, j)) || xn != yn) return 0;
    for (int k = 0; k < xn; k++) if (!nt_nodes_equal(nt, xa[k], ya[k])) return 0;
  }
  return 1;
}
void nt_copy_refs(NodeTable *nt, int dst_id, int src_id) {
  int nrefs = nt_num_refs(nt, src_id);
  for (int j = 0; j < nrefs; j++) {
    const char *k = nt_ref_key_at(nt, src_id, j);
    int ref = nt_ref_at(nt, src_id, j);
    nt_node_set_ref(nt, dst_id, k, ref);
  }
}
static void replace_ref_stored(NodeTable *nt, int parent, int old_child, int new_child) {
  SpNode *nd = (SpNode *)node_at(nt, parent);
  if (!nd || old_child == new_child) return;
  int changed = 0;
  if (nd->rmask)
    for (int k = 0; k < NT_HREF_COUNT; k++)
      if (((nd->rmask >> k) & 1) && nd->href[k] == old_child) {
        nd->href[k] = new_child;
        nt_parents_moved(nt, parent, old_child, new_child);
        changed = 1;
      }
  for (int r = 0; r < nd->nr; r++)
    if (nd->r[r].ref == old_child) {
      nd->r[r].ref = new_child;
      nt_parents_moved(nt, parent, old_child, new_child);
      changed = 1;
    }
  if (changed) {
    nt_elab_touch(nt, parent);
    nt_sof_touch_ref(nt, parent, new_child);
    if (nd->kind == NK_AssocNode) pm_flags_clear_up(nt, parent, 1, NT_PMF_STALE_KWH);
    if (nt_is_const_ref_or_hdr_kind((NodeKind)nd->kind)) nt->const_ver++;
    nt->edits++; nt_note_edited(nt, parent);
  }
}
void nt_replace_ref_in_place(NodeTable *nt, int parent, int old_child, int new_child) {
  int off = nt_views_off(nt);
  replace_ref_stored(nt, parent, old_child, new_child);
  nt_views_on(nt, off);
}
void nt_set_arr_elem_at(NodeTable *nt, int id, int arr_i, int elem_j, int child) {
  SpNode *nd = (SpNode *)node_at(nt, id);
  if (!nd || arr_i < 0 || elem_j < 0) return;
  int *slot = NULL;
  if (NT_HARR_TAG(nd)) {
    if (arr_i == 0) {
      if (elem_j >= nd->harr_n) return;
      slot = &nd->harr[elem_j];
    } else {
      arr_i--;
    }
  }
  if (!slot) {
    if (arr_i >= nd->na || elem_j >= nd->a[arr_i].n) return;
    slot = &nd->a[arr_i].ids[elem_j];
  }
  int was = *slot;
  if (was == child) return;
  nt_elab_touch(nt, id);
  nt_sof_touch_ref(nt, id, child);
  nd->pm_flags = 0;
  if (nd->kind == NK_KeywordHashNode) pm_flags_clear_up(nt, id, 1, NT_PMF_STALE_ARGS);
  else if (nd->kind == NK_InterpolatedStringNode) nt->pm_flags_stale |= NT_PMF_STALE_ISTR;
  *slot = child;
  nt->edits++; nt_note_edited(nt, id);
  nt_parents_moved(nt, id, was, child);
}
void nt_copy_arrs(NodeTable *nt, int dst_id, int src_id) {
  int na = nt_num_arrs(nt, src_id);
  for (int j = 0; j < na; j++) {
    int n = 0;
    const char *k = nt_arr_key_at(nt, src_id, j);
    const int *ids = nt_arr_at(nt, src_id, j, &n);
    nt_node_set_arr(nt, dst_id, k, ids, n);
  }
}
/* Flatten nested InterpolatedStringNode parts into a flat leaf list. */
void nt_interp_flatten(const NodeTable *nt, int id, int **out, int *n, int *cap) {
  int pn = 0;
  const int *parts = nt_arr(nt, id, "parts", &pn);
  for (int k = 0; k < pn; k++) {
    int part = parts[k];
    if (nt_kind(nt, part) == NK_InterpolatedStringNode) {
      nt_interp_flatten(nt, part, out, n, cap);
      continue;
    }
    if (*n >= *cap) {
      int ncap = *cap ? *cap * 2 : 8;
      *out = sp_xrealloc(*out, (size_t)ncap * sizeof(int));
      *cap = ncap;
    }
    (*out)[(*n)++] = part;
  }
}

/* Does the InterpolatedStringNode id fold to one literal: every leaf part of
   its flattened tree a StringNode (`"a" "b"`, a squiggly heredoc whose lines
   indent differently)? That is the condition emit_interp folds on
   (ndyn_or_scalar == 0), asked of the node alone. */
int interp_is_literal_fold(const NodeTable *nt, int id) {
  int hint = nt_istr_literal_fold_hint(nt, id);
  if (hint >= 0) return hint;
  int *flat = NULL, n = 0, cap = 0, fold = 1;
  nt_interp_flatten(nt, id, &flat, &n, &cap);
  for (int k = 0; k < n && fold; k++)
    if (nt_kind(nt, flat[k]) != NK_StringNode) fold = 0;
  free(flat);
  return fold;
}

/* Are the bytes literal id spells, a StringNode or a tree interp_is_literal_fold
   folds, all ASCII? Such a literal is read as written in any ASCII-compatible
   encoding, so a text it is appended to keeps its own. */
int str_literal_ascii(const NodeTable *nt, int id) {
  int *flat = &id, n = 1, cap = 0, ok = 1;
  if (nt_kind(nt, id) == NK_InterpolatedStringNode) { flat = NULL; n = 0; nt_interp_flatten(nt, id, &flat, &n, &cap); }
  for (int k = 0; k < n && ok; k++) {
    const unsigned char *s = (const unsigned char *)nt_str(nt, flat[k], "content");
    size_t len = s ? nt_str_len(nt, flat[k], "content") : 0;
    ok = nt_kind(nt, flat[k]) == NK_StringNode;
    for (size_t i = 0; i < len && ok; i++) ok = s[i] < 0x80;
  }
  if (flat != &id) free(flat);
  return ok;
}

void nt_replace_arr_in_place(NodeTable *nt, int parent, int old_child, int new_child) {
  SpNode *nd = (SpNode *)node_at(nt, parent);
  if (!nd || old_child == new_child) return;
  int changed = 0;
  if (NT_HARR_TAG(nd)) {
    for (int j = 0; j < nd->harr_n; j++)
      if (nd->harr[j] == old_child) {
        nd->harr[j] = new_child;
        nt_parents_moved(nt, parent, old_child, new_child);
        changed = 1;
      }
  }
  for (int a = 0; a < nd->na; a++)
    for (int j = 0; j < nd->a[a].n; j++)
      if (nd->a[a].ids[j] == old_child) {
        nd->a[a].ids[j] = new_child;
        nt_parents_moved(nt, parent, old_child, new_child);
        changed = 1;
      }
  if (changed) {
    nt_elab_touch(nt, parent);
    nt_sof_touch_ref(nt, parent, new_child);
    nd->pm_flags = 0;
    if (nd->kind == NK_KeywordHashNode) pm_flags_clear_up(nt, parent, 1, NT_PMF_STALE_ARGS);
    else if (nd->kind == NK_InterpolatedStringNode) nt->pm_flags_stale |= NT_PMF_STALE_ISTR;
    nt->edits++; nt_note_edited(nt, parent);
  }
}

int sp_is_fiber_storage_recv(const NodeTable *nt, int recv) {
  if (recv < 0) return 0;
  NodeKind rk = nt_kind(nt, recv);
  if (rk == NK_NONE) return 0;
  if (rk == NK_ConstantReadNode ||
      (rk == NK_ConstantPathNode && nt_ref(nt, recv, "parent") < 0)) {
    const char *rn = nt_str(nt, recv, "name");
    return rn && sp_streq(rn, "Fiber");
  }
  if (rk == NK_CallNode) {
    const char *rn = nt_str(nt, recv, "name");
    int rr = nt_ref(nt, recv, "receiver");
    if (!rn || !sp_streq(rn, "current") || rr < 0) return 0;
    NodeKind rrk = nt_kind(nt, rr);
    const char *rrn = nt_str(nt, rr, "name");
    return rrk == NK_ConstantReadNode && rrn && sp_streq(rrn, "Fiber");
  }
  return 0;
}

int nt_call_args_plain(const NodeTable *nt, int id) {
  int args = nt_ref(nt, id, "arguments");
  if (args < 0) return 1;
  if (args < nt->count) {
    const SpNode *nd = &nt->nodes[args];
    if (nd->kind == NK_ArgumentsNode && (nd->pm_flags & NT_PMF_VALID) && !(nt->pm_flags_stale & NT_PMF_STALE_ARGS))
      return (nd->pm_flags & NT_PMF_ARGS_SPLAT) == 0;
  }
  int argc = 0;
  const int *argv = nt_arr(nt, args, "arguments", &argc);
  return !nt_argv_has(nt, argv, argc, NT_ARG_SPLAT | NT_ARG_BLOCK);
}

/* Copy the subtree at `root` of `src` into `dst` (every field, children
   recursively); the new root's id in dst, or -1. A desugar parses a snippet
   into its own table and grafts the result into the program's. */
static int nt_import_rec(NodeTable *dst, const NodeTable *src, int root, int *map) {
  const SpNode *sn = &src->nodes[root];
  int id = nt_new_kind(dst, (NodeKind)sn->kind);
  if (id < 0) return -1;
  map[root] = id;
  if (sn->name_sym) {
    dst->nodes[id].name_sym = nt_sym_intern(dst, src->sym_cstr[sn->name_sym], src->sym_len[sn->name_sym]);
  }
  for (int j = 0; j < sn->ns; j++) {
    unsigned char pooled = 0;
    char *v = nt_val_alloc(dst, sn->s[j].val, sn->s[j].val_len, &pooled);
    node_add_str(dst, &dst->nodes[id], sn->s[j].key, strlen(sn->s[j].key), v, sn->s[j].val_len, pooled);
  }
  for (int k = 0; k < 4; k++) if ((sn->posmask >> k) & 1) nt_node_set_int(dst, id, NT_POS_KEYS[k], sn->pos[k]);
  for (int k = 0; k < NT_CF_COUNT; k++) if ((sn->cmask >> k) & 1) nt_node_set_int(dst, id, NT_CFLAG_KEYS[k], (sn->cflags >> k) & 1);
  if (sn->himask & NT_HI_DECL) {
    int dv = sn->decl >= 0 && sn->decl < src->count ? map[sn->decl] : -1;
    if (dv >= 0) nt_node_set_int(dst, id, "decl", dv);
  }
  if (sn->himask & NT_HI_DEPTH) nt_node_set_int(dst, id, "depth", sn->depth);
  if (sn->himask & NT_HI_VALUE) nt_node_set_int(dst, id, "value", sn->hval);
  if (sn->himask & NT_HI_FLAGS) nt_node_set_int(dst, id, "flags", sn->hval);
  for (int j = 0; j < sn->ni; j++) {
    long long v = sn->i[j].val;
    if (!strcmp(sn->i[j].key, "decl")) {   /* the scope's copy: an ancestor, so already imported; one outside has none */
      v = v >= 0 && v < src->count ? map[v] : -1;
      if (v < 0) continue;
    }
    nt_node_set_int(dst, id, sn->i[j].key, v);
  }
  if (src->pass_flags && root < src->pass_flags_cap && src->pass_flags[root])
    nt_pass_flag_set(dst, id, src->pass_flags[root]);
  if (src->const_id && root < src->const_id_cap && src->const_id[root])
    nt_const_id_set(dst, id, src->const_id[root] - 1);
  int nrefs = nt_node_ref_count(sn);
  for (int j = 0; j < nrefs; j++) {
    int loc = nt_node_ref_locate(sn, j);
    const char *rk = loc >= 0 ? NT_HREF_KEYS[loc] : sn->r[-loc - 1].key;
    int rv = loc >= 0 ? sn->href[loc] : sn->r[-loc - 1].ref;
    int ch = rv >= 0 ? nt_import_rec(dst, src, rv, map) : -1;
    nt_node_set_ref(dst, id, rk, ch);
  }
  unsigned htag = NT_HARR_TAG(sn);
  if (htag) {
    int n = sn->harr_n;
    int *ids = n > 0 ? sp_xmalloc(sizeof(int) * (size_t)n) : NULL;
    for (int q = 0; q < n; q++) ids[q] = sn->harr[q] >= 0 ? nt_import_rec(dst, src, sn->harr[q], map) : -1;
    nt_node_set_arr(dst, id, NT_HARR_KEYS[htag], ids, n);
    free(ids);
  }
  for (int j = 0; j < sn->na; j++) {
    int n = sn->a[j].n;
    int *ids = sp_xmalloc(sizeof(int) * (size_t)n);
    for (int q = 0; q < n; q++) ids[q] = sn->a[j].ids[q] >= 0 ? nt_import_rec(dst, src, sn->a[j].ids[q], map) : -1;
    nt_node_set_arr(dst, id, sn->a[j].key, ids, n);
    free(ids);
  }
  if (!src->pm_flags_stale) dst->nodes[id].pm_flags = sn->pm_flags;
  return id;
}
/* dst learns the long names of src. A graft imports a text's statements one by one from the same table, and a table
   only gains names: the ones an earlier import from src brought are not gone through again. */
static void nt_bound_merge(NodeTable *dst, const NodeTable *src) {
  if (!src->bound_n) return;
  size_t from = src->sym_table_id && dst->bound_src == src->sym_table_id ? dst->bound_src_n : 0;
  for (size_t i = from; i < src->bound_n; i++) {
    const NtBoundName *b = &src->bound_names[i];
    nt_bound_register(dst, b->held, b->written, strlen(b->written));
  }
  dst->bound_src = src->sym_table_id;
  dst->bound_src_n = src->bound_n;
}
int nt_import_subtree(NodeTable *dst, const NodeTable *src, int root) {
  if (!dst || !src || root < 0 || root >= src->count) return -1;
  dst->has_cext_decls |= src->has_cext_decls;
  nt_bound_merge(dst, src);
  int *map = sp_xmalloc(sizeof(int) * (size_t)src->count);
  for (int i = 0; i < src->count; i++) map[i] = -1;
  int id = nt_import_rec(dst, src, root, map);
  free(map);
  return id;
}

/* ---- a scope's local names ---- */

const char *const *nt_scope_locals(const NodeTable *nt, int id, int *out_n) {
  NodeTable *t = (NodeTable *)nt;   /* (the split is a memo, not the tree) */
  const char *s = nt_str(nt, id, "locals");
  if (out_n) *out_n = 0;
  if (!s || !*s) return NULL;
  if (id >= t->nsplit_at) {
    int old = t->nsplit_at;
    SP_VEC_ENSURE(t->split_at, t->nsplit_at, id + 1, 16);
    memset(t->split_at + old, 0, (size_t)(t->nsplit_at - old) * sizeof *t->split_at);
  }
  if (!t->split_at[id]) {
    SP_VEC_ENSURE(t->splits, t->csplits, t->nsplits + 1, 16);
    t->splits[t->nsplits] = (struct NtScopeSplit){0};
    t->split_at[id] = ++t->nsplits;
  }
  /* (the entries move as they grow; the names handed out are their own) */
  struct NtScopeSplit *e = &t->splits[t->split_at[id] - 1];
  if (e->src != s) {
    int n = 1;
    for (const char *p = s; *p; p++) if (*p == ',') n++;
    free(e->buf); free(e->names);
    e->buf = dup_n(s, strlen(s));
    e->names = sp_xmalloc((size_t)n * sizeof *e->names);
    int k = 0;
    for (char *p = e->buf; ; ) {
      char *c = strchr(p, ',');
      if (c) *c = '\0';
      if (*p) e->names[k++] = p;
      if (!c) break;
      p = c + 1;
    }
    e->n = k;
    e->src = s;
  }
  if (out_n) *out_n = e->n;
  return e->names;
}

int nt_scope_has_local(const NodeTable *nt, int id, const char *name) {
  int n = 0;
  const char *const *ls = nt_scope_locals(nt, id, &n);
  for (int i = 0; name && i < n; i++) if (sp_streq(ls[i], name)) return 1;
  return 0;
}

void nt_scope_locals_set(NodeTable *nt, int id, const char *const *names, int n) {
  size_t len = 1;
  for (int i = 0; i < n; i++) len += strlen(names[i]) + 1;
  char *joined = sp_xmalloc(len);
  char *w = joined;
  for (int i = 0; i < n; i++) {
    size_t l = strlen(names[i]);
    if (i) *w++ = ',';
    memcpy(w, names[i], l); w += l;
  }
  *w = '\0';
  nt_node_set_str(nt, id, "locals", joined);
  free(joined);
}

int nt_block_local_node(const NodeTable *nt, int blk, const char *name) {
  int n = 0;
  const int *ids;
  if (blk < 0 || !name) return -1;
  if (nt_kind(nt, blk) == NK_LambdaNode) ids = nt_arr(nt, blk, "block_locals", &n);
  else {
    int bp = nt_ref(nt, blk, "parameters");
    ids = bp >= 0 && nt_kind(nt, bp) == NK_BlockParametersNode ? nt_arr(nt, bp, "locals", &n) : NULL;
  }
  for (int i = 0; i < n; i++) {
    const char *bn = nt_str(nt, ids[i], "name");
    if (bn && sp_streq(bn, name)) return ids[i];
  }
  return -1;
}

/* Does a node of kind k bind a name as a parameter, or as a destructured
   target of one? (A block-local does not.) */
static int nt_names_a_binding(NodeKind k) {
  return (nt_is_param_kind(k) && k != NK_ForwardingParameterNode && k != NK_NoKeywordsParameterNode) ||
         k == NK_LocalVariableTargetNode;
}

static NtWalkAction nt_param_binds_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  if (nt_names_a_binding(nt_kind(nt, id))) {
    const char *pn = nt_str(nt, id, "name");
    if (pn && sp_streq(pn, (const char *)ud)) return NT_WALK_STOP;
  }
  return NT_WALK_CONTINUE;
}

int nt_param_binds(const NodeTable *nt, int id, const char *name) {
  return nt_walk_preorder(nt, id, nt_param_binds_cb, (void *)name);
}

/* Keep short paths on the stack. The caller either supplies a bounded
   buffer or asks for the complete, owned spelling via allocated. */
static int nt_render_const_path(const NodeTable *nt, int id, char *out, size_t cap,
                                unsigned flags, int *rooted, char **allocated) {
  if (rooted) *rooted = 0;
  if (!allocated) {
    if (!out || !cap) return 0;
    out[0] = '\0';
  }
  const char *local[32], **parts = local;
  int room = (int)(sizeof local / sizeof *local), n = 0, cur = id, is_root = 0;
  while (cur >= 0) {
    if (n >= nt->count) goto fail;   /* cyclic parent links */
    NodeKind k = nt_kind(nt, cur);
    if (cur == id) {
      if ((flags & NT_CP_WRITE) && k == NK_ConstantWriteNode) k = NK_ConstantReadNode;
      else if ((flags & NT_CP_TARGET) && k == NK_ConstantPathTargetNode) k = NK_ConstantPathNode;
    }
    const char *nm = nt_str(nt, cur, "name");
    if ((flags & NT_CP_WRITTEN_NAME) && nm) {
      const char *wn = nt_str(nt, cur, "written_name");
      if (wn) nm = wn;
    }
    if (!nm || !*nm || (k != NK_ConstantPathNode && k != NK_ConstantReadNode)) {
      if (flags & NT_CP_PARTIAL) break;
      goto fail;
    }
    if (n == room) {
      int spill = parts == local;
      parts = sp_vec_grow(spill ? NULL : parts, &room, n + 1, 0, sizeof *parts);
      if (spill) memcpy(parts, local, sizeof local);
    }
    parts[n++] = nm;
    if (k == NK_ConstantReadNode) break;
    cur = nt_ref(nt, cur, "parent");
    if (cur < 0) { is_root = 1; break; }
  }
  if (!n) goto fail;
  if (flags & NT_CP_STRIP_ROOT_OBJECT) {
    while (is_root && n > 1 && sp_streq(parts[n - 1], "Object")) n--;
  }
  else if (flags & NT_CP_STRIP_OBJECT) {
    if (n > 1 && sp_streq(parts[n - 1], "Object")) n--;
  }
  size_t off = (flags & NT_CP_PREFIX_ROOT) && is_root ? 2 : 0;
  if (allocated) {
    cap = off + 1;
    for (int i = 0; i < n; i++) {
      size_t len = strlen(parts[i]), sep = i ? 2 : 0;
      if (cap > SIZE_MAX - sep || len > SIZE_MAX - cap - sep) nt_oom();
      cap += sep + len;
    }
    out = sp_xmalloc(cap);
  }
  if (off >= cap) goto fail;
  if (off) out[0] = out[1] = ':';
  for (int i = n - 1; i >= 0; i--) {
    size_t sl = strlen(parts[i]);
    size_t sep = i == n - 1 ? 0 : 2;
    if (sep >= cap - off || sl >= cap - off - sep) {
      if (flags & NT_CP_PARTIAL) {
        int w = snprintf(out + off, cap - off, "%s%s", sep ? "::" : "", parts[i]);
        if (w >= 0) off = cap - 1;
        break;
      }
      goto fail;
    }
    if (sep) { out[off++] = ':'; out[off++] = ':'; }
    memcpy(out + off, parts[i], sl);
    off += sl;
  }
  out[off] = '\0';
  if (rooted) *rooted = is_root;
  if (allocated) *allocated = out;
  if (parts != local) free(parts);
  return 1;
fail:
  if (parts != local) free(parts);
  if (allocated) free(out);
  else out[0] = '\0';
  return 0;
}

int nt_const_path_text(const NodeTable *nt, int id, char *out, size_t cap,
                       unsigned flags, int *rooted) {
  return nt_render_const_path(nt, id, out, cap, flags, rooted, NULL);
}

char *nt_const_path_dup(const NodeTable *nt, int id, unsigned flags, int *rooted) {
  char *out = NULL;
  nt_render_const_path(nt, id, NULL, 0, flags, rooted, &out);
  return out;
}

/* Reconstruct the written constant path of a ConstantPathNode / ConstantReadNode
   into `out`, dropping a leading `Object::` (Object's constants are top-level,
   #3976). Stops at any non-constant prefix (`BLOCK::CODE`). */
void const_path_written(const NodeTable *nt, int id, char *out, size_t cap) {
  (void)nt_const_path_text(nt, id, out, cap,
                           NT_CP_WRITTEN_NAME | NT_CP_STRIP_OBJECT | NT_CP_PARTIAL, NULL);
}
