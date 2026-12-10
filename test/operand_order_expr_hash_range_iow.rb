# Operand evaluation order and prelude capture for expression-form Hash#[]=,
# IndexOrWrite/IndexAndWrite, Range literals, Hash literals, and CallOperatorWrite.

# 1. Expr-form Hash#[]= (Int, Symbol, String, and Poly keys/values with preludes)
def test_expr_hash_set
  x = 1
  hi = { 1 => 0, 2 => 0 }
  r1 = (hi[x] = [x = 2, 99].size)
  p [:hi, r1, hi[1], hi[2], x]

  h1 = { a: 0 }
  h2 = { a: 0 }
  h = h1
  r2 = (h[:a] = (h = h2; [10, 20, 30].size))
  p [:hsym, r2, h1[:a], h2[:a]]

  k = "a"
  hs = { "a" => 0, "b" => 0 }
  r3 = (hs[k] = [k = "b", 1, 2, 3].size)
  p [:hstr, r3, hs["a"], hs["b"], k]

  p1 = { 1 => "init" }
  pk = 1
  r4 = (p1[pk] = [pk = 2, "val"].last)
  p [:hpoly, r4, p1[1], p1[2], pk]

  # Poly-valued hash with rebinding key and freshly built String value
  p2 = { 1 => "init" }
  k2 = 1
  r5 = (p2[k2] = (k2 = 2; "a" + ("b" * 40)))
  p [:hpoly_str, r5.length, p2[1].length, k2]
end

def pair_arg(a, b)
  [a, b]
end

# 2. IndexOrWrite / IndexAndWrite (expr & stmt) across Hash, Array, and Poly
def test_index_or_and_write
  log = []
  # Int-valued Hash with prelude-emitting RHS (expr form)
  hi = { 1 => 10 }
  r1 = (hi[2] ||= [log << :hi_miss, 1, 2].size)
  r2 = (hi[1] ||= (log << :hi_skip; [1, 2].size))
  r3 = (hi[1] &&= [log << :hi_and_hit, 1, 2, 3].size)
  r4 = (hi[9] &&= (log << :hi_and_skip; [1].size))
  p [:iow_hi_expr, r1, r2, r3, r4, hi[1], hi[2], hi[9], log]

  # Int-valued Hash (stmt form) with prelude in key after recv side effect
  log.clear
  hs_ref = { 1 => 10 }
  (log << :r1; hs_ref)[[log << :k1, 2].last] ||= [log << :v1, 77].last
  (log << :r2; hs_ref)[[log << :k2, 1].last] &&= [log << :v2, 88].last
  p [:iow_hi_stmt, hs_ref[1], hs_ref[2], log]

  # String-valued Hash (expr & stmt)
  log.clear
  hstr = { "a" => "one" }
  rs1 = ((log << :sr1; hstr)[[log << :sk1, "b"].last] ||= [log << :sv1, "two"].last)
  rs2 = ((log << :sr2; hstr)[[log << :sk2, "a"].last] ||= (log << :sv_skip; ["nope"].first))
  p [:iow_hstr_expr, rs1, rs2, hstr["a"], hstr["b"], log]

  # Typed Arrays (Int, Float, String, Poly) expr & stmt with key preludes
  log.clear
  ai = [0, 10]
  ra1 = ((log << :ar1; ai)[[log << :ak1, 2].last] ||= [log << :av1, 42].last)
  (log << :ar2; ai)[[log << :ak2, 1].last] &&= [log << :av2, 99].last
  p [:iow_ai, ra1, ai, log]

  log.clear
  af = [1.5]
  rf1 = ((log << :fr1; af)[[log << :fk1, 1].last] ||= [log << :fv1, 2.5].last)
  (log << :fr2; af)[[log << :fk2, 0].last] &&= [log << :fv2, 3.5].last
  p [:iow_af, rf1, af, log]

  log.clear
  astr = ["x"]
  ras1 = ((log << :sar1; astr)[[log << :sak1, 1].last] ||= [log << :sav1, "y"].last)
  (log << :sar2; astr)[[log << :sak2, 0].last] &&= [log << :sav2, "z"].last
  p [:iow_astr, ras1, astr, log]

  log.clear
  ap = [nil, "ok"]
  rap1 = ((log << :par1; ap)[[log << :pak1, 0].last] ||= [log << :pav1, 7].last)
  (log << :par2; ap)[[log << :pak2, 1].last] &&= [log << :pav2, "yes"].last
  p [:iow_ap, rap1, ap, log]

  # Poly receiver (expr & stmt) with Int, String, and Poly keys
  log.clear
  box = [{ 1 => nil, "k" => nil, :s => nil }, [nil]]
  pr = box[0]
  rp1 = ((log << :pr1; pr)[[log << :pk1, 1].last] ||= [log << :pv1, 11].last)
  rp2 = ((log << :pr2; pr)[[log << :pk2, "k"].last] ||= [log << :pv2, "vv"].last)
  rp3 = ((log << :pr3; pr)[[log << :pk3, :s].last] ||= [log << :pv3, :ok].last)
  (log << :pr4; pr)[[log << :pk4, 1].last] &&= [log << :pv4, 22].last
  p [:iow_poly, rp1, rp2, rp3, pr[1], pr["k"], pr[:s], log]

  # Nested inside an outer call argument with a range-sum prelude (tests fresh-buffer g_pre capture)
  log.clear
  hn = { 1 => 10 }
  p [:iow_nested, pair_arg(0, (hn[2] ||= (1..[2, 3].size).sum)), hn[2]]
  # Stmt form with pure prelude RHS on already-present key
  hn[1] ||= (1..[2, 3].size).sum
  hn[3] ||= (1..[2, 3, 4].size).sum
  p [:iow_pure_stmt, hn[1], hn[3]]
end

# 3. Range literals (Float, Int, nil-end, Time, and Object)
class OrdBox
  include Comparable
  attr_reader :n
  def initialize(n)
    @n = n
  end
  def <=>(other)
    @n <=> other.n
  end
  def succ
    OrdBox.new(@n + 1)
  end
end

def maybe_num(k)
  if k == 0
    1.25
  elsif k == 1
    2
  else
    nil
  end
end

def test_range_literals
  log = []

  fx = 1.5
  rf1 = fx..([fx = 4.5, 9.0].first)
  p [:frange_mut, rf1.begin, rf1.end, fx]

  rf2 = (log << :fl; 1.0)..([log << :fr, 2.5].last)
  p [:frange_log, rf2.begin, rf2.end, log]

  rf3 = (1.5)..([maybe_num(0), maybe_num(1)].first)
  rf4 = (1.5)..([maybe_num(2)].first)
  p [:frange_poly, rf3.begin, rf3.end, rf4.begin, rf4.end]

  ix = 1
  ri1 = ix..([ix = 5, 6].size)
  p [:irange_mut, ri1.begin, ri1.end, ix]

  log.clear
  ri2 = (log << :il; nil)..([log << :ir, 4].last)
  p [:irange_nil, ri2.begin, ri2.end, log]

  log.clear
  t1 = Time.utc(2025, 1, 1)
  t2 = Time.utc(2025, 1, 2)
  rt = (log << :tl; t1)..([log << :tr, t2].last)
  p [:trange_log, rt.begin == t1, rt.end == t2, log]

  log.clear
  ro = (log << :ol; OrdBox.new(1))..(OrdBox.new([log << :or, 3].last))
  p [:orange_log, ro.begin.n, ro.end.n, log]
end

# 4. Hash literal with non-allocating side-effect key before allocating value
def test_hash_literal_side_effect_key
  x = 0
  h1 = { (x += 1) => [x, x + 10], (x += 1) => [x, x + 10] }
  p [:hlit_arr, h1, x]

  y = 0
  h2 = { (y += 1) => [y, y + 1].size + y, (y += 1) => [y, y + 1, y + 2].size + y }
  p [:hlit_int, h2, y]

  # Mutable String key with in-place mutation before rebind / later-pair rebind
  s1 = +"hello"
  h3 = { s1 => (s1 << ("!" * 40); s1 = +"other"; 1) }
  p [:hlit_mut_str1, h3.keys.first.length, h3["hello" + ("!" * 40)], s1]

  s2 = +"hello"
  h4 = { s2 => (s2 << ("!" * 40); 1), "z" => (s2 = +"other"; 2) }
  p [:hlit_mut_str2, h4["hello" + ("!" * 40)], h4["z"], s2]
end

# 5. CallOperatorWriteNode with freshly returned receiver and allocating RHS
class Accum
  attr_accessor :label, :total
  def initialize(label, total)
    @label = label
    @total = total
  end
end

def make_accum(label, total)
  Accum.new(label, total)
end

def alloc_noise(n)
  s = +""
  i = 0
  while i < n
    s << "x"
    i += 1
  end
  s
end

def test_call_op_write_rooting
  a = make_accum("a", 10)
  a.total += alloc_noise(200).length
  r1 = (make_accum("b", 5).total += alloc_noise(200).length)
  r2 = (make_accum("c", 0).label += alloc_noise(50))
  p [:opwrite, a.total, r1, r2.length]
end

test_expr_hash_set
test_index_or_and_write
test_range_literals
test_hash_literal_side_effect_key
test_call_op_write_rooting
