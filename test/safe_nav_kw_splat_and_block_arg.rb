# Safe-navigation calls with keyword splats (`o&.m(k: (x += 1), **{ q: x }, &blk)`)
# and Symbol/poly block operands (`o&.m(&(h[:late] = 1; :to_s))`) evaluate
# operands in CRuby's left-to-right order when the receiver is non-nil and skip
# all argument/block evaluation and to_proc conversion when the receiver is nil.
class C
  def m_kw(k: 0, q: 0, &b)
    [k, q, b ? b.call(42) : :noblock]
  end
  def m_rest(**kw, &b)
    [kw, b ? b.call(42) : :noblock]
  end
  def m_nob(k: 0, q: 0)
    [k, q]
  end
  def m_rest_nob(**kw)
    kw
  end
  def m_pos(h, &b)
    [h, b ? b.call(42) : :noblock]
  end
  def m_pos_rest(a, **kw, &b)
    [a, kw, b ? b.call(42) : :noblock]
  end
  def m_pos_rest_nob(a, **kw)
    [a, kw]
  end
  def m_pos_kw(a, q: 0, &b)
    [a, q, b ? b.call(42) : :noblock]
  end
  def m_pos2(a, h, &b)
    [a, h, b ? b.call(42) : :noblock]
  end
  def m_pos2_nob(a, h)
    [a, h]
  end
  def m2(&b)
    b ? b.call(42) : :noblock
  end
  def m2a(a, &b)
    [a, b ? b.call(42) : :noblock]
  end
  def m3
    block_given? ? yield(42) : :noblock
  end
end

class D
  def m_kw(k: 0, q: 0, &b)
    [:d, k, q, b ? b.call(42) : :noblock]
  end
  def m_rest(**kw, &b)
    [:d, kw, b ? b.call(42) : :noblock]
  end
  def m_nob(k: 0, q: 0)
    [:d, k, q]
  end
  def m_pos_rest(a, **kw, &b)
    [:d, a, kw, b ? b.call(42) : :noblock]
  end
  def m_pos2(a, h, &b)
    [:d, a, h, b ? b.call(42) : :noblock]
  end
  def m2(&b)
    [:d, b ? b.call(42) : :noblock]
  end
end

class ToP
  def initialize(log, tag)
    @log = log
    @tag = tag
  end
  def to_proc
    @log << [:to_proc, @tag]
    ->(v) { [@tag, v] }
  end
end

def get_sym(h, key, sym)
  h[key] = 1
  sym
end

def mk_o(log, v)
  log << :recv
  v
end

o = ARGV.empty? ? C.new : nil
onil = ARGV.empty? ? nil : C.new
po = [C.new, D.new, nil][ARGV.size]
ponil = [nil, C.new, D.new][ARGV.size]
blk = ->(v) { v + 10 }

# 1. Keyword argument side effect before **{ q: x } (direct, kwrest, pos, poly, nil)
x = 1; p [:kw_safe_nonnil, o&.m_kw(k: (x += 1), **{ q: x }, &blk), x]
x = 1; be = 0; p [:kw_safe_nil, onil&.m_kw(k: (x += 1), **{ q: x }, &(be += 1; blk)), x, be]
x = 1; p [:rest_safe_nonnil, o&.m_rest(k: (x += 1), **{ q: x }, &blk), x]
x = 1; be = 0; p [:rest_safe_nil, onil&.m_rest(k: (x += 1), **{ q: x }, &(be += 1; blk)), x, be]
x = 1; p [:rest_nonsafe, C.new.m_rest(k: (x += 1), **{ q: x }, &blk), x]
x = 1; p [:rest_nob_safe, o&.m_rest_nob(k: (x += 1), **{ q: x }), x]
x = 1; p [:pos_safe_nonnil, o&.m_pos(k: (x += 1), **{ q: x }, &blk), x]
x = 1; p [:pos_nonsafe, C.new.m_pos(k: (x += 1), **{ q: x }, &blk), x]
x = 1; p [:poly_kw_nonnil, po&.m_kw(k: (x += 1), **{ q: x }, &blk), x]
x = 1; be = 0; p [:poly_kw_nil, ponil&.m_kw(k: (x += 1), **{ q: x }, &(be += 1; blk)), x, be]
x = 1; p [:poly_rest_nonnil, po&.m_rest(k: (x += 1), **{ q: x }, &blk), x]
x = 1; p [:poly_nob_nonnil, po&.m_nob(k: (x += 1), **{ q: x }), x]

log_p = []
x = 1; p [:poly_kw_order, po&.m_kw(k: (log_p << :k; x += 1), **{ q: (log_p << :q; x) }, &blk), x, log_p]

# 1b. Positional argument side effect before pure **{ a: x } (safe/direct, with/without &blk, poly)
x = 1; p [:pos_rest_safe_blk, o&.m_pos_rest((x += 1), **{ a: x }, &blk), x]
x = 1; p [:pos_rest_safe_nob, o&.m_pos_rest_nob((x += 1), **{ a: x }), x]
x = 1; p [:pos_rest_direct_blk, C.new.m_pos_rest((x += 1), **{ a: x }, &blk), x]
x = 1; p [:pos_rest_direct_nob, C.new.m_pos_rest_nob((x += 1), **{ a: x }), x]
x = 1; p [:pos_kw_safe_blk, o&.m_pos_kw((x += 1), **{ q: x }, &blk), x]
x = 1; p [:pos2_safe_blk, o&.m_pos2((x += 1), **{ a: x }, &blk), x]
x = 1; p [:pos2_safe_nob, o&.m_pos2_nob((x += 1), **{ a: x }), x]
x = 1; p [:pos2_direct_blk, C.new.m_pos2((x += 1), **{ a: x }, &blk), x]
x = 1; p [:pos2_direct_nob, C.new.m_pos2_nob((x += 1), **{ a: x }), x]
x = 1; p [:poly_pos_rest_safe_blk, po&.m_pos_rest((x += 1), **{ a: x }, &blk), x]
x = 1; p [:poly_pos2_safe_blk, po&.m_pos2((x += 1), **{ a: x }, &blk), x]

# 2. Safe calls with &(h[:late] = 1; :to_s) and computed/conditional Symbol or poly block args
h = {}; p [:seq_m2_nonnil, o&.m2(&(h[:late] = 1; :to_s)), h]
h = {}; p [:seq_m2_nil, onil&.m2(&(h[:late] = 1; :to_s)), h]
h = {}; p [:seq_m3_nonnil, o&.m3(&(h[:late] = 1; :to_s)), h]
h = {}; p [:seq_m3_nil, onil&.m3(&(h[:late] = 1; :to_s)), h]
h = {}; p [:seq_poly_nonnil, po&.m2(&(h[:late] = 1; :to_s)), h]
h = {}; p [:seq_poly_nil, ponil&.m2(&(h[:late] = 1; :to_s)), h]

arr = ARGV.empty? ? [1, 2] : nil
arrnil = ARGV.empty? ? nil : [1, 2]
h = {}; p [:seq_arr_nonnil, arr&.map(&(h[:late] = 1; :to_s)), h]
h = {}; p [:seq_arr_nil, arrnil&.map(&(h[:late] = 1; :to_s)), h]

h = {}; p [:call_sym_nonnil, o&.m2(&get_sym(h, :g, :to_s)), h]
h = {}; p [:call_sym_nil, onil&.m2(&get_sym(h, :g, :to_s)), h]
p [:cond_sym_nonnil, o&.m2(&(ARGV.empty? ? :to_s : :succ))]
p [:cond_sym_nil, onil&.m2(&(ARGV.empty? ? :to_s : :succ))]
h = {}; p [:poly_seq_nonnil, o&.m2(&(h[:q] = 1; ARGV.empty? ? :to_s : ->(v) { v })), h]
h = {}; p [:poly_seq_nil, onil&.m2(&(h[:q] = 1; ARGV.empty? ? :to_s : ->(v) { v })), h]

# 3. Side-effect order: receiver -> arguments -> block operand -> to_proc conversion
log1 = []
p [:order_sym_nonnil, mk_o(log1, C.new)&.m2a((log1 << :arg; 7), &(log1 << :blk; :to_s)), log1]
log2 = []
p [:order_sym_nil, mk_o(log2, nil)&.m2a((log2 << :arg; 7), &(log2 << :blk; :to_s)), log2]
x = 1
p [:order_arg_before_cond_sym, o&.m2a((x += 1), &(x == 2 ? :to_s : :succ)), x]
log3 = []
p [:order_toproc_nonnil, mk_o(log3, C.new)&.m2a((log3 << :arg; 7), &(log3 << :blk; ToP.new(log3, :tp))), log3]
log4 = []
p [:order_toproc_nil, mk_o(log4, nil)&.m2a((log4 << :arg; 7), &(log4 << :blk; ToP.new(log4, :tp))), log4]

# 4. Combined kw + kwsplat + Symbol block operand
x = 1; h = {}
p [:combined_nonnil, o&.m_rest(k: (x += 1), **{ q: x }, &(h[:late] = 1; :to_s)), x, h]
x = 1; h = {}
p [:combined_nil, onil&.m_rest(k: (x += 1), **{ q: x }, &(h[:late] = 1; :to_s)), x, h]

# 5. Literal nil receiver and loop over mixed receivers
h = {}
p [:lit_nil_seq, nil&.m2(&(h[:late] = 1; :to_s)), h]

log5 = []
res_loop = [C.new, nil, D.new, nil].each_with_index.map do |r, i|
  r&.m2(&(log5 << i; i.even? ? :to_s : :succ))
end
p [:loop_safe_sym, res_loop, log5]
