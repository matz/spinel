class MutPos
  def initialize(s)
    @s = s
  end

  def to_int
    @s.replace("z" * 100)
    0
  end
end

def run(label)
  r = yield
  puts "#{label} => #{r.inspect}"
rescue Exception => e
  puts "#{label} => RAISE #{e.class}: #{e.message}"
end

run("pos=2 miss")  { "abc".match(/b/, 2) { |m| [:hit, m[0]] } }
run("pos=1 hit")   { "abc".match(/b/, 1) { |m| [:hit, m[0]] } }
run("pos=-2 hit")  { "abc".match(/b/, -2) { |m| [:hit, m[0]] } }
run("pos=-1 miss") { "abc".match(/b/, -1) { |m| [:hit, m[0]] } }
run("pos=2 2nd")   { "abcb".match(/b/, 2) { |m| [m[0], m.begin(0)] } }
run("pos oob")     { "abc".match(/b/, 99) { |m| m[0] } }
run("mut in arg")  { s = "abc".dup; s.match(/z/, (s.replace("z" * 100); 0)) { |m| m[0] } }
run("mut to_int")  { s = "abc".dup; s.match(/z/, MutPos.new(s)) { |m| m[0] } }
run("kwarg")       { "abc".match(/b/, foo: 1) { |m| m[0] } }
run("splat []")    { a = []; "abc".match(/a/, *a) { |m| m[0] } }
run("splat [2]")   { a = [2]; "abc".match(/b/, *a) { |m| m[0] } }
run("splat [1]")   { a = [1]; "abc".match(/b/, *a) { |m| m[0] } }
run("splat [1,2]") { a = [1, 2]; "abc".match(/b/, *a) { |m| m[0] } }
run("splat 2x []") { a = []; b = []; "abc".match(/b/, *a, *b) { |m| m[0] } }
run("splat [] [2]"){ a = []; b = [2]; "abc".match(/b/, *a, *b) { |m| m[0] } }
run("argc 3")      { "abc".match(/b/, 1, 2) { |m| m[0] } }
run("nil str")     { s = (1 == 2 ? "abc" : nil); s.match(/b/, "x") { |m| m[0] } }

def poly_match(x, pos)
  x.match(/b/, pos) { |m| [m[0], m.begin(0)] }
end
run("poly str 2")  { poly_match("abc", 2) }
run("poly str 1")  { poly_match("abc", 1) }
run("poly str 2b") { poly_match("abcb", 2) }
run("poly sym 2")  { poly_match(:abc, 2) }
run("poly sym 1")  { poly_match(:abc, 1) }
run("poly int")    {
  log = []
  x = (1 == 1 ? 123 : "abc")
  begin
    x.match(/b/, (log << :pos; 1)) { |m| m[0] }
  rescue => e
    [log, e.class, e.message]
  end
}
run("poly mut")    {
  s = "abc".dup
  x = (1 == 1 ? s : :other)
  x.match(/z/, (s.replace("z" * 100); 0)) { |m| m[0] }
}
run("poly splat")  {
  x = (1 == 1 ? "abcb" : :other)
  a = [2]
  x.match(/b/, *a) { |m| [m[0], m.begin(0)] }
}
run("poly splat2") {
  x = (1 == 1 ? "abcb" : :other)
  a = [1, 2]
  x.match(/b/, *a) { |m| m[0] }
}
run("last_match")  {
  "abc".match(/b/, 1) { |m| m[0] }
  hit = $~ ? $~[0] : nil
  "abc".match(/b/, 2) { |m| m[0] }
  miss = $~ ? $~[0] : nil
  [hit, miss]
}
run("empty kw")    { "abc".match(/b/, **{}) { |m| m[0] } }
run("pos+emptykw") { "abc".match(/b/, 2, **{}) { |m| m[0] } }
run("pos+kw")      { "abc".match(/b/, 1, foo: 1) { |m| m[0] } }
run("pos+hash")    { "abc".match(/b/, 1, {a: 1}) { |m| m[0] } }
run("splat+kw")    { a = [1]; "abc".match(/b/, *a, foo: 1) { |m| m[0] } }
def poly_md(flag)
  flag ? "abc".match(/a/) : "abc"
end
run("md+empty")    { a = ARGV.empty? ? [] : [0]; poly_md(ARGV.empty?).match(/a/, *a) { |m| m[0] } }

def poly_re(flag)
  flag ? /a/ : "abc"
end
run("nilre+oob")   { re = ARGV.empty? ? nil : /b/; "abc".match(re, 100) }
run("nilre+str")   { re = ARGV.empty? ? nil : /b/; "abc".match(re, "x") }
run("re_subj+3")   { poly_re(ARGV.empty?).match(/b/, 1, 2) { |m| m[0] } }
run("re_subj+nil") { re = ARGV.empty? ? nil : /b/; poly_re(ARGV.empty?).match(re, "x") }
run("typed re+3")  { (/a/).match(/b/, 1, 2) { |m| m[0] } }
run("typed bool+2"){ true.match(/b/, 1) { |m| m[0] } }
run("dyn re blk")  { re = ARGV.empty? ? /b/ : /c/; "abcb".match(re, 2) { |m| [m[0], m.begin(0)] } }
run("interp blk")  { ch = ARGV.empty? ? "b" : "c"; "abcb".match(/#{ch}/, 2) { |m| [m[0], m.begin(0)] } }
run("dyn re mut")  { re = ARGV.empty? ? /z/ : /q/; s = "abc".dup; s.match(re, MutPos.new(s)) { |m| m[0] } }
run("dyn re 3arg") { re = ARGV.empty? ? /b/ : /c/; "abc".match(re, 1, 2) { |m| m[0] } }
run("re match? 1") { poly_re(ARGV.empty?).match?(/b/, 1) }
run("re match? n") { re = ARGV.empty? ? nil : /b/; poly_re(ARGV.empty?).match?(re, "x") }
run("str match? n"){ re = ARGV.empty? ? nil : /b/; "abc".match?(re, "x") }
run("re splat []") { a = ARGV.empty? ? [] : [0]; poly_re(ARGV.empty?).match(/b/, *a) }
run("re splat [1]"){ a = ARGV.empty? ? [1] : []; poly_re(ARGV.empty?).match(/b/, *a) }
run("rt kw empty") { h = ARGV.empty? ? {} : {a: 1}; "abc".match(/b/, **h) { |m| m[0] } }
run("rt kw nonemp"){ h = ARGV.empty? ? {a: 1} : {}; "abc".match(/b/, **h) { |m| m[0] } }
run("utf8 pos")    { "あいうえお".match(/う/, 2) { |m| [m[0], m.begin(0)] } }
run("utf8 miss")   { "あいうえお".match(/う/, 3) { |m| m[0] } }
run("outside mut") { s = "a" * 100; s.match(/#{s.replace("z" * 500); "z"}/, 0) { |m| m[0] } }
run("sym dyn blk") { ch = ARGV.empty? ? "b" : "c"; :abc.match(/#{ch}/) { |m| m[0] } }
run("nil dyn blk") { re = ARGV.empty? ? /b/ : /c/; nil.match(re) { |m| m[0] } }
run("bool dyn blk"){ re = ARGV.empty? ? /b/ : /c/; true.match(re) { |m| m[0] } }
run("nstr dyn blk"){ re = ARGV.empty? ? /b/ : /c/; s = ARGV.empty? ? nil : "abc"; s.match(re) { |m| m[0] } }
run("polyre dyn1") { ch = ARGV.empty? ? "b" : "c"; poly_re(ARGV.empty?).match(/#{ch}/) { |m| m[0] } }
run("polyre new1") { poly_re(ARGV.empty?).match(Regexp.new("b")) { |m| m[0] } }
run("proc pos hit"){ pr = proc { |m| [:pr, m[0], m.begin(0)] }; s = ["abcb", 1][0]; s.match(/b/, 2, &pr) }
run("proc pos mis"){ pr = proc { |m| [:pr, m[0]] }; s = ["abc", 1][0]; s.match(/a/, 1, &pr) }
run("str proc pos"){ pr = proc { |m| [:pr, m[0], m.begin(0)] }; "abcb".match(/b/, 2, &pr) }
class SwapPrPos
  def to_int
    $swap_pr = proc { |_| :new }
    2
  end
end
run("poly &$pr to_int swap") {
  $swap_pr = proc { |m| [:old, m.begin(0)] }
  s = ["abcb", 1][0]
  pos = SwapPrPos.new
  [s.match(/b/, pos, &$swap_pr), $swap_pr.call(nil)]
}
run("poly &$pr arg then swap") {
  $swap_pr = proc { |_| :init }
  s = ["abcb", 1][0]
  pos = SwapPrPos.new
  [s.match(/b/, ($swap_pr = proc { |m| [:from_arg, m.begin(0)] }; pos), &$swap_pr), $swap_pr.call(nil)]
}
run("poly &$pr splat swap") {
  $swap_pr = proc { |m| [:old_splat, m.begin(0)] }
  s = ["abcb", 1][0]
  a = [SwapPrPos.new]
  [s.match(/b/, *a, &$swap_pr), $swap_pr.call(nil)]
}
run("poly &.match &$pr swap") {
  $swap_pr = proc { |m| [:old_safe, m.begin(0)] }
  s = ["abcb", 1][0]
  n = [nil, "abcb"][0]
  pos = SwapPrPos.new
  log = []
  r_nil = n&.match(/b/, (log << :arg; pos), &$swap_pr)
  r_hit = s&.match(/b/, pos, &$swap_pr)
  [r_nil, log, r_hit, $swap_pr.call(nil)]
}
run("str &$pr to_int swap") {
  $swap_pr = proc { |m| [:old_str, m.begin(0)] }
  pos = SwapPrPos.new
  ["abcb".match(/b/, pos, &$swap_pr), $swap_pr.call(nil)]
}
class DynSendBox
  def initialize(p); @pr = p; end
  def go(cond, s)
    s.send(cond ? :match : :sub, /b/, &@pr)
  end
end
run("poly dyn_name &@pr") {
  box = DynSendBox.new(proc { |m| m.is_a?(MatchData) ? [:md, m[0]] : "X" })
  s = ["abcb", 1][0]
  [box.go(true, s), box.go(false, s)]
}
class ToASwap
  def to_a
    $to_a_box.swap!
    [2]
  end
end
class ToABox
  def initialize(p); @pr = p; end
  def swap!; @pr = proc { |m| [:from_to_a, m.begin(0)] }; end
  def go(s, a)
    s.match(/b/, *a, &@pr)
  end
end
run("poly *to_a then &@pr") {
  $to_a_box = ToABox.new(proc { |m| [:old, m.begin(0)] })
  r1 = $to_a_box.go(["abcb", 1][0], ToASwap.new)
  $to_a_box = ToABox.new(proc { |m| [:old, m.begin(0)] })
  a_poly = ARGV.empty? ? ToASwap.new : [2]
  r2 = $to_a_box.go(["abcb", 1][0], a_poly)
  $to_a_box = ToABox.new(nil)
  r3 = $to_a_box.go(["abcb", 1][0], a_poly)
  [r1, r2, r3]
}
class SafeIvarMatch
  def initialize(p); @pr = p; end
  def go(n, log); n&.match(/b/, (log << :arg; 2), &@pr); end
end
run("poly &.match ivar/closure/conv") {
  log1 = []
  n = ARGV.empty? ? nil : "abcb"
  r1 = SafeIvarMatch.new(proc { |m| m[0] }).go(n, log1)
  lpr = proc { |m| m[0] }
  _ = -> { lpr = proc { |_| :other } }
  log2 = []
  r2 = n&.match(/b/, (log2 << :arg; 2), &lpr)
  y1 = ARGV.empty? ? 123 : proc { |m| m[0] }
  y2 = ARGV.empty? ? 123 : (ARGV.size == 1 ? proc { |m| m[0] } : nil)
  r3 = n&.match(/b/, &y1)
  r4 = n&.match(/b/, &y2)
  log3 = []
  s = ["abcb", 1][0]
  err = nil
  begin
    s.match(/b/, (log3 << :arg; 2), &y1)
  rescue TypeError => e
    err = e.class
  end
  $to_a_box = ToABox.new(proc { |m| [:old, m.begin(0)] })
  en = Enumerator.new { |y| $to_a_box.swap!; y << 2 }
  r5 = $to_a_box.go(s, en)
  [r1, log1, r2, log2, r3, r4, err, log3, r5]
}
class DynSplatBox
  def initialize(p); @pr = p; end
  def go(cond, s, a)
    s.send(cond ? :match : :sub, /b/, *a, &@pr)
  end
end
run("poly dyn_name splat &@pr") {
  s = ["abcb", 1][0]
  box = DynSplatBox.new(proc { |m| m.is_a?(MatchData) ? [:md, m[0], m.begin(0)] : "X" })
  en_match = Enumerator.new { |y| y << 2 }
  en_sub = Enumerator.new { |y| y << "Y" }
  [box.go(true, s, en_match), box.go(false, s, en_sub)]
}
class MyIdx
  include Comparable
  attr_reader :n
  def initialize(n); $my_idx_calls += 1; @n = n; end
  def <=>(o); @n <=> o.n; end
  def succ; MyIdx.new(@n + 1); end
  def to_int; @n; end
end
class RangeSplatBox
  def initialize(p); @pr = p; end
  def go_var(s, r); s.match(/b/, *r, &@pr); end
  def go_lit(s); s.match(/b/, *(MyIdx.new(2)..MyIdx.new(2)), &@pr); end
  def go_time(s); s.match(/b/, *(Time.at(0)..Time.at(0)), &@pr); end
  def go_endless_time(s); s.match(/b/, *(Time.at(0)..), &@pr); end
  def go_beginless_time(s); s.match(/b/, *(..Time.at(0)), &@pr); end
end
run("poly obj/time range splat &@pr") {
  s = ["abcb", 1][0]
  box = RangeSplatBox.new(proc { |m| [:ok, m.begin(0)] })
  $my_idx_calls = 0
  r1 = box.go_var(s, MyIdx.new(2)..MyIdx.new(2))
  c1 = $my_idx_calls
  $my_idx_calls = 0
  r2 = box.go_lit(s)
  c2 = $my_idx_calls
  e1 = begin; box.go_time(s); rescue => e; [e.class, e.message]; end
  e2 = begin; box.go_endless_time(s); rescue => e; [e.class, e.message]; end
  e3 = begin; box.go_beginless_time(s); rescue => e; [e.class, e.message]; end
  e4 = begin; s.match(/b/, *(1..:a), &proc { |m| m.begin(0) }); rescue => e; e.class; end
  e5 = begin; s.match(/b/, *("a"..:b), &proc { |m| m.begin(0) }); rescue => e; e.class; end
  [r1, c1, r2, c2, e1, e2, e3, e4, e5]
}
class DynBlockArgBox
  def initialize(p); @pr = p; end
  def go(cond, s)
    x = 99
    r = s.send(cond ? :match : :sub, /b/, [cond ? 2 : "2"].map { |x| x }.first, &@pr)
    [r, x]
  end
  def go_blk(cond, s)
    x = 77
    r = s.send(cond ? :match : :sub, /b/, &proc { |x| x.is_a?(MatchData) ? x[0] : "Z" })
    [r, x]
  end
end
run("poly sym/conv_ahead/dyn_block_arg") {
  s = ["abcb", 1][0]
  y1 = ARGV.empty? ? :to_a : 123
  y2 = ARGV.empty? ? :to_a : proc { |m| m.to_a }
  y_bad = ARGV.empty? ? 123 : proc { |a, b| a <=> b }
  y_ok = ARGV.empty? ? proc { |a, b| b <=> a } : 123
  e_sort = begin; [2, 1].sort(&y_bad); rescue => e; e.class; end
  e_fill = begin; [0, 0].fill(&y_bad); rescue => e; e.class; end
  db = DynBlockArgBox.new(proc { |m| m.is_a?(MatchData) ? m.begin(0) : "W" })
  [s.match(/b/, 2, &y1), s&.match(/b/, 2, &y1), s.match(/b/, 2, &y2), s&.match(/b/, 2, &y2),
   e_sort, [1, 2].sort(&y_ok), e_fill, db.go(true, s), db.go(false, s),
   db.go_blk(true, s), db.go_blk(false, s)]
}
class SplatEvalBox
  def initialize(p); @pr = p; end
  def go_int(s, log); s.match(/b/, *(log << :eval; 2), &@pr); end
  def go_srange(s, log); s.match(/b/, *((log << :lo; "a")..(log << :hi; "a")), &@pr); end
  def go_beg(s); s.match(/b/, *(.."c"), &@pr); end
  def go_r(s, y); s.match(/b/, *("a"..y), &@pr); end
  def go_l(s, x); s.match(/b/, *(x.."c"), &@pr); end
end
run("poly splat single-eval and str-range variants") {
  s = ["abcb", 1][0]
  sb = SplatEvalBox.new(proc { |m| m.begin(0) })
  log1 = []
  r1 = sb.go_int(s, log1)
  log2 = []
  e_sr = begin; sb.go_srange(s, log2); rescue => e; e.class; end
  e_beg = begin; sb.go_beg(s); rescue => e; e.class; end
  y = ARGV.empty? ? :b : "c"
  x = ARGV.empty? ? :a : "a"
  e_r = begin; sb.go_r(s, y); rescue => e; e.class; end
  e_l = begin; sb.go_l(s, x); rescue => e; e.class; end
  [r1, log1, e_sr, log2, e_beg, e_r, e_l]
}
run("dyn_name enum_chain with conv_ahead") {
  arr = [1, 2, 3, 4]
  seen = []
  y = ARGV.empty? ? proc { |x, i| seen << [x, i] } : 123
  log1 = []
  r1 = (log1 << :r; arr).each_slice((log1 << :s; 2)).send(false ? :with_index : :to_a, &y)
  log2 = []
  r2 = (log2 << :r; arr).each_slice((log2 << :s; 2)).send(true ? :with_index : :to_a, &y)
  [r1, log1, r2, log2, seen]
}
class DynToProcConv
  def to_proc; proc { |*x| x }; end
end
class DynPairConv
  def to_proc; ->(x, i) { [x, i] }; end
end
run("dyn_name enum_chain with to_proc block arg") {
  arr = [1, 2, 3, 4]
  log1 = []
  r1 = arr.each_slice(2).send(ARGV.empty? ? :take : :with_index, *(log1 << :a; [1]), &DynToProcConv.new)
  log2 = []
  seen = []
  r2 = arr.each_slice(2).send(!ARGV.empty? ? :take : :with_index, *(log2 << :b; [1]), &proc { |x, i| seen << [x, i] })
  r3 = [10, 20, 30].each_with_index.send(ARGV.empty? ? :map : :to_a, &DynPairConv.new)
  [r1, log1, r2, log2, seen, r3]
}
class DynLogConv
  def initialize(l); @l = l; end
  def to_proc; @l << :tp; proc { |*a| a }; end
end
class DynMMToProc
  def method_missing(m, *a); m == :to_proc ? proc { |*x| [:mm, x] } : super; end
end
class DynMM2ToProc
  def respond_to_missing?(m, inc = false); m == :to_proc || super; end
  def method_missing(m, *a); m == :to_proc ? proc { |*x| [:mm2, x] } : super; end
end
class DynPlainObj; end
class DynMapDummy
  def map; :dummy; end
end
def dyn_cmp(a, b); a <=> b; end
run("dyn_name enum_chain to_proc order, mm to_proc, and safe-nav cmp_nilable") {
  l = []
  r1 = (l << :r; [1, 2, 3, 4]).each_slice((l << :s; 2)).send(ARGV.empty? ? :with_index : :to_a, &(l << :e; DynLogConv.new(l)))
  y = ARGV.empty? ? DynPlainObj.new : proc { |i| i + 1 }
  e1 = begin; [0, 0].fill(&y); rescue => e; e.class; end
  e2 = begin; "".match(/z/, &y); rescue => e; e.class; end
  ym = ARGV.empty? ? DynMMToProc.new : proc { |x| x }
  r_mm1 = [nil, nil].fill(&ym)
  r_mm2 = "".match(/z/, &ym)
  r_mm3 = "ab".match(/b/, &DynMM2ToProc.new)
  log_c = []
  yc = ARGV.empty? ? proc { |a, b| a <=> b } : (ARGV.size == 1 ? method(:dyn_cmp) : nil)
  _ = -> { yc = nil }
  r_c = (log_c << :r; [[2, 1], 1][0]).map&.sort(&yc)
  [r1, l, e1, e2, r_mm1, r_mm2, r_mm3.first, r_c, log_c]
}
run("multi-splat match, dyn enum order, safe-nav cmp acting, nested block to_proc") {
  a = [0]
  b = []
  h = {}
  m1 = "abc".match(/b/, *a, *b)
  m2 = "abc".match(/b/, *a, *b) { |m| m[0] }
  m3 = "abc".match(/b/, 0, **h)
  m4 = "abc".match(/b/, 0, **h) { |m| m[0] }
  l1 = []
  r1 = (l1 << :r; [1, 2]).each_with_object((l1 << :s; [])).send(ARGV.empty? ? :map : :to_a, &(l1 << :e; DynLogConv.new(l1)))
  l2 = []
  r2 = (l2 << :r; [1, 2, 3, 4]).each_slice(2).with_index((l2 << :s; 1)).send(ARGV.empty? ? :map : :to_a, &(l2 << :e; DynLogConv.new(l2)))
  yc = ARGV.empty? ? proc { |u, v| u <=> v } : method(:dyn_cmp)
  lc = []
  na = ARGV.empty? ? nil : [2, 1]
  rc = na&.sort(&(lc << :e; yc))
  x = 99
  rt = [1, 2].map(&(ARGV.empty? ? [proc { |x| x + 10 }].map { |x| x }.first : DynToProcConv.new))
  [m1&.[](0), m2, m3&.[](0), m4, r1, l1, r2, l2, rc, lc, rt, x]
}
class NullableStrSplatBox
  def initialize(p); @pr = p; end
  def go(s, flag)
    a = flag ? nil : "1"
    s.match(/b/, *a, &@pr)
  end
end
def pick_dyn_conv(flag); flag ? DynToProcConv.new : nil; end
run("nullable str splat, dyn_name pick conv, and MatchData match") {
  r_ns = NullableStrSplatBox.new(proc { |m| m[0] }).go("abcb", true)
  r_pick = [1, 2].send(ARGV.empty? ? :map : :select, &pick_dyn_conv(true))
  md = ARGV.empty? ? "abc".match(/a/) : "abc"
  emp = ARGV.empty? ? [] : [0]
  e_md1 = begin; md.match(/a/, *emp); rescue => e; e.class; end
  e_md2 = begin; md.match(/a/, 0); rescue => e; e.class; end
  ch = ARGV.empty? ? "b" : "c"
  rp = ARGV.empty? ? /a/ : "abc"
  e_rp1 = begin; rp.match(/#{ch}/); rescue => e; e.class; end
  e_rp2 = begin; rp.match(Regexp.new("b")); rescue => e; e.class; end
  e_md3 = begin; md.match(/#{ch}/); rescue => e; e.class; end
  pr_md = proc { |g| g }
  r_md4 = md.match(0, &pr_md)
  [r_ns, r_pick, e_md1, e_md2, e_rp1, e_rp2, e_md3, r_md4]
}
def fwd_match_b2(x, &b); x.match(/b/, 2, &b); end
def fwd_match_b1(x, &b); x.match(/b/, &b); end
def fwd_match_anon(x, &); x.match(/b/, 2, &); end
def fwd_match_interp(x, ch, &b); x.match(/#{ch}/, &b); end
class RePosSwap
  def initialize(fn); @fn = fn; end
  def to_int; @fn.call; 2; end
end
run("Regexp#match(str, pos) blocks/procs and poly &b/& forwarding") {
  re = ARGV.empty? ? /b/ : /c/
  r1 = re.match("abcb", 2) { |m| [:hit, m[0], m.begin(0)] }
  $re_pr = proc { |m| [:old, m.begin(0)] }
  r2 = /b/.match("abcb", 2, &$re_pr)
  r3 = re.match("abcb", RePosSwap.new(-> { $re_pr = proc { |_| :new } }), &$re_pr)
  r3_after = $re_pr.call(nil)
  lpr = proc { |m| [:old_l, m.begin(0)] }
  r4 = /b/.match("abcb", RePosSwap.new(-> { lpr = proc { |_| :new_l } }), &lpr)
  r4_after = lpr.call(nil)
  s = ["abcb", 1][0]
  ch = ARGV.empty? ? "b" : "c"
  [r1, r2, r3, r3_after, r4, r4_after,
   fwd_match_b2(s)&.begin(0), fwd_match_b2(s) { |m| m.begin(0) },
   fwd_match_b1(s)&.begin(0), fwd_match_b1(s) { |m| m.begin(0) },
   fwd_match_anon(s)&.begin(0), fwd_match_anon(s) { |m| m.begin(0) },
   fwd_match_interp(s, ch) { |m| m[0] }]
}
class ReMutPos
  def initialize(s); @s = s; end
  def to_int; @s.replace("z" * 100); 0; end
end
run("Regexp#match splats, kwargs, live mutation, and nil/bool dyn match") {
  re = ARGV.empty? ? /b/ : /c/
  a0 = ARGV.empty? ? [] : [0]
  ax = ["x"]
  r1 = re.match("abcb", *a0) { |m| m[0] }
  e1 = begin; re.match("abcb", *ax) { |m| m[0] }; rescue => e; e.class; end
  r2 = re.match("abcb", **{}) { |m| m[0] }
  r3 = /b/.match("abcb", **{}) { |m| m[0] }
  e2 = begin; /b/.match("abcb", foo: 1) { |m| m[0] }; rescue => e; e.class; end
  s1 = +"abc"
  r4 = /z/.match(s1, ReMutPos.new(s1)) { |m| m[0] }
  s2 = +"abc"
  re_z = ARGV.empty? ? /z/ : /q/
  r5 = re_z.match(s2, ReMutPos.new(s2)) { |m| m[0] }
  s3 = +"abc"
  x3 = ARGV.empty? ? s3 : :other
  r6 = re_z.match(x3, ReMutPos.new(s3)) { |m| m[0] }
  s4 = +"abc"
  r7 = /z/.match(s4, (s4.replace("z" * 100); 0)) { |m| m[0] }
  ch = ARGV.empty? ? "b" : "c"
  e3 = begin; nil.match(/#{ch}/); rescue => e; e.class; end
  e4 = begin; true.match(/#{ch}/); rescue => e; e.class; end
  ns = ARGV.empty? ? nil : "abc"
  e5 = begin; ns.match(/b/); rescue => e; e.class; end
  e6 = begin; ns.match(/#{ch}/); rescue => e; e.class; end
  [r1, e1, r2, r3, e2, r4, r5, r6, r7, e3, e4, e5, e6]
}

# a position past the end is the end
p "abc".match(/$/, 99).begin(0), "abc".match(/$/, 99) { |m| m.begin(0) }, "abc".match(/b/, 99)
