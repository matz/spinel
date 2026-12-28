# Regression test for emit_scalar_recv_arms refactoring, Float eval order,
# nullable Float/String guards, and Float#round/floor/ceil/truncate keyword rejection.

def run(label)
  p [label, yield]
rescue => e
  p [label, e.class, e.message]
end

# 1. Float#coerce left-to-right evaluation order across arg types
log = []
r = (log << :r; 1.5).coerce((log << :a; 2))
p [:coerce_int, r, log]

log = []
r = (log << :r; 1.5).coerce((log << :a; 2.5))
p [:coerce_flt, r, log]

log = []
r = (log << :r; 1.5).coerce((log << :a; Rational(3, 2)))
p [:coerce_rat, r, log]

log = []
r = (log << :r; 1.5).coerce((log << :a; Complex(2, 0)))
p [:coerce_cmp, r, log]

log = []
r = (log << :r; 1.5).coerce((log << :a; 10**20))
p [:coerce_big, r, log]

log = []
r = (log << :r; 1.5).coerce((log << :a; "3.5"))
p [:coerce_str, r, log]

log = []
run(:coerce_cmp_im) { begin; (log << :r; 1.5).coerce((log << :a; Complex(1, 2))); rescue RangeError => e; e.class; end }
p [:coerce_cmp_im_log, log]

# 2. Nullable Float receiver with coerce / divmod / round
h = { a: 1.5 }
log = []
run(:nil_coerce_str) { (log << :r; h[:miss]).coerce((log << :a; "bad")) }
p [:nil_coerce_str_log, log]

log = []
run(:nil_coerce_int) { (log << :r; h[:miss]).coerce((log << :a; 2)) }
p [:nil_coerce_int_log, log]

log = []
px = ARGV.empty? ? "bad" : 2.0
run(:nil_divmod_poly) { (log << :r; h[:miss]).divmod((log << :a; px)) }
p [:nil_divmod_poly_log, log]

p [:nil_flt_to_i_to_f, h[:miss].to_i, h[:miss].to_f, h[:a].to_i, h[:a].to_f]

# 3. Float#round / floor / ceil / truncate non-literal ndigits eval order
n = ARGV.empty? ? 1 : 2
log = []
r = (log << :r; 1.56).round((log << :a; n))
p [:round_nonlit, r, log]

log = []
run(:nil_round_nonlit) { (log << :r; h[:miss]).round((log << :a; n)) }
p [:nil_round_nonlit_log, log]

# 4. Float#floor/ceil/truncate with keywords and non-Integer first arg
log = []
run(:floor_str_kw) { (log << :r; 1.5).floor((log << :a; "x"), half: (log << :k; :up)) }
p [:floor_str_kw_log, log]

log = []
run(:ceil_flt_kw) { (log << :r; 1.5).ceil((log << :a; 1.5), half: (log << :k; :even)) }
p [:ceil_flt_kw_log, log]

run(:trunc_kw_only) { 1.5.truncate(half: :up) }

# 5. Nullable String receiver with 0-arg delete/count & upto / affix splat
sh = { a: "abc" }
run(:nil_str_delete0) { sh[:miss].delete }
run(:nil_str_count0) { sh[:miss].count }
p [:str_upto, "a".upto("c").to_a, "a".upto("c", true).to_a]
sp = ARGV.empty? ? ["a", "b"] : ["z"]
p [:str_affix_splat, "abc".start_with?(*sp), "abc".end_with?(*sp)]

# 6. Nullable Float coerce/round with nullable Int / invalid poly arg & spilled arg prelude
fa = [1.5]
ih = { "a" => 1 }
log = []
run(:nil_coerce_nil_int) { (log << :r; fa[5]).coerce((log << :a; ih["miss"])) }
p [:nil_coerce_nil_int_log, log]

log = []
run(:nil_round_nil_int) { (log << :r; fa[5]).round((log << :a; ih["miss"])) }
p [:nil_round_nil_int_log, log]

bad_nd = ARGV.empty? ? "bad" : 1
log = []
run(:nil_round_bad_poly) { (log << :r; fa[5]).round((log << :a; bad_nd)) }
p [:nil_round_bad_poly_log, log]

log = []
r = (log << :r; 1.5).coerce([(log << :a; 1), 2].length)
p [:coerce_pre_spill, r, log]

log = []
r = (log << :r; 1.56).round([(log << :a; 1)].length)
p [:round_pre_spill, r, log]

hm = ARGV.empty? ? :even : :up
log = []
run(:nil_round_dyn_half) { (log << :r; fa[5]).round((log << :a; 1), half: (log << :k; hm)) }
p [:nil_round_dyn_half_log, log]

log = []
run(:nil_round_dyn_half_nil_nd) { (log << :r; fa[5]).round((log << :a; ih["miss"]), half: (log << :k; hm)) }
p [:nil_round_dyn_half_nil_nd_log, log]
