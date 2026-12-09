# Edge tests for Round-2 PR 9: polymorphic select!/filter!/reject!/keep_if/delete_if,
# block uniq, single-probe group_by, and O(N) sum("")/sum([])/sum(init) { ... }.

class PolyDummy
  def select!(&b); self; end
  def filter!(&b); self; end
  def reject!(&b); self; end
  def keep_if(&b); self; end
  def delete_if(&b); self; end
  def uniq(&b); []; end
  def group_by(&b); {}; end
  def sum(init = 0, &b); init; end
end

def poly(x, flag = true)
  flag ? x : PolyDummy.new
end

class Item
  attr_reader :v
  def initialize(v); @v = v; end
  def to_s; "I(#{@v})"; end
  def inspect; "I(#{@v})"; end
end

# ---- 1. In-place select!/filter!/reject!/keep_if/delete_if on all array kinds ----

# PolyArray
a = [1, "a", 2, "b", 3, nil]
r = poly(a).select! { |x| x.is_a?(Integer) }
puts "poly select!: r=#{r.inspect} same=#{r.equal?(a)} a=#{a.inspect}"
r2 = poly(a).select! { |x| x > 0 }
puts "poly select! noop: r=#{r2.inspect} a=#{a.inspect}"
r3 = poly(a).keep_if { |x| x > 0 }
puts "poly keep_if noop: r=#{r3.inspect} same=#{r3.equal?(a)}"

b = [1, "a", 2, "b", 3]
r = poly(b).filter! { |x| x.is_a?(String) }
puts "poly filter!: r=#{r.inspect} same=#{r.equal?(b)}"

c = [1, "a", 2, "b", 3]
r = poly(c).reject! { |x| x.is_a?(Integer) }
puts "poly reject!: r=#{r.inspect} same=#{r.equal?(c)}"
r2 = poly(c).reject! { |x| x.is_a?(Integer) }
puts "poly reject! noop: r=#{r2.inspect}"
r3 = poly(c).delete_if { |x| x.is_a?(Integer) }
puts "poly delete_if noop: r=#{r3.inspect} same=#{r3.equal?(c)}"

# IntArray: plain, shifted (start > 0), nullable (nilbits)
ia = [1, 2, 3, 4, 5, 6]
r = poly(ia).select! { |x| x.odd? }
puts "int plain select!: r=#{r.inspect} a=#{ia.inspect}"

ia_sh = [10, 20, 30, 40, 50, 60]
ia_sh.shift
ia_sh.shift
r = poly(ia_sh).reject! { |x| x == 40 }
puts "int shifted reject!: r=#{r.inspect} a=#{ia_sh.inspect}"

ia_nil = [1, 2]
ia_nil[5] = 6
ia_nil.shift
# ia_nil is now [2, nil, nil, nil, 6] with start=1 and nilbits set!
r = poly(ia_nil).select! { |x| x.nil? || x > 2 }
puts "int shifted+nil select!: r=#{r.inspect} a=#{ia_nil.inspect}"
ia_nil.push(7)
puts "int shifted+nil after push: #{ia_nil.inspect}"
r = poly(ia_nil).delete_if { |x| x.nil? }
puts "int shifted+nil delete_if nil: r=#{r.inspect} a=#{ia_nil.inspect}"
ia_nil.push(8)
puts "int shifted+nil after nil-drop push: #{ia_nil.inspect}"

# FloatArray: plain and nullable
fa = [1.5, 2.5, 3.5, 4.5]
r = poly(fa).select! { |x| x > 2.0 }
puts "float plain select!: r=#{r.inspect} a=#{fa.inspect}"

fa_nil = [1.0]
fa_nil[4] = 5.0
# [1.0, nil, nil, nil, 5.0]
r = poly(fa_nil).reject! { |x| x == 1.0 }
puts "float nil reject!: r=#{r.inspect} a=#{fa_nil.inspect}"
r = poly(fa_nil).select! { |x| !x.nil? }
puts "float nil drop all nils: r=#{r.inspect} a=#{fa_nil.inspect}"
fa_nil.push(6.0)
puts "float nil after push: #{fa_nil.inspect}"

# StrArray: plain and nullable
sa = ["alpha", "be", "gamma", "do"]
r = poly(sa).keep_if { |s| s.length > 2 }
puts "str keep_if: r=#{r.inspect} a=#{sa.inspect}"

sa_nil = ["x"]
sa_nil[3] = "y"
r = poly(sa_nil).select! { |s| s.nil? || s == "y" }
puts "str nil select!: r=#{r.inspect} a=#{sa_nil.inspect}"

# SymArray
syma = [:a, :bb, :ccc, :d]
r = poly(syma).reject! { |s| s.to_s.length > 1 }
puts "sym reject!: r=#{r.inspect} a=#{syma.inspect}"

# PtrArray (user objects)
pa = [Item.new(1), Item.new(2), Item.new(3), Item.new(4)]
r = poly(pa).select! { |it| it.v.even? }
puts "ptr select!: r=#{r.map(&:to_s).inspect}"

# ---- 2. Unwind safety: break, raise, throw mid-iteration ----

%i[select! filter! reject! keep_if delete_if].each do |m|
  x = [1, 2, 3, 4, 5]
  ret = poly(x).send(m) { |v| break :stopped if v == 3; v.odd? }
  puts "break #{m}: ret=#{ret.inspect} x=#{x.inspect}"
end

# break on shifted+nullable IntArray
xn = [1, 2]
xn[5] = 6
xn.shift
# [2, nil, nil, nil, 6]
ret = poly(xn).select! { |v| break :b if v == 6; v.nil? }
puts "break int shifted+nil: ret=#{ret.inspect} xn=#{xn.inspect}"
xn.push(9)
puts "break int shifted+nil push: #{xn.inspect}"

# break on nullable FloatArray
xf = [1.0]
xf[4] = 5.0
# [1.0, nil, nil, nil, 5.0]
ret = poly(xf).select! { |v| break :bf if v == 5.0; !v.nil? }
puts "break float nil: ret=#{ret.inspect} xf=#{xf.inspect}"
xf.push(9.0)
puts "break float nil push: #{xf.inspect}"

# break on StrArray
xs = ["a", "b", "c", "d", "e"]
ret = poly(xs).reject! { |v| break :bs if v == "d"; v == "a" || v == "c" }
puts "break str: ret=#{ret.inspect} xs=#{xs.inspect}"

# raise mid-iteration
%i[select! filter! reject! keep_if delete_if].each do |m|
  x = [1, 2, 3, 4, 5]
  begin
    poly(x).send(m) { |v| raise "boom" if v == 4; v.odd? }
  rescue RuntimeError => e
    puts "raise #{m}: msg=#{e.message} x=#{x.inspect}"
  end
end

# throw mid-iteration
xt = [1, 2, 3, 4, 5]
res = catch(:done) { poly(xt).select! { |v| throw :done, 99 if v == 4; v.odd? } }
puts "throw select!: res=#{res.inspect} xt=#{xt.inspect}"

# ---- 3. Block mutating self: push, pop, shift, clear, replace, freeze ----

am = [1, 2, 3]
r = poly(am).select! { |x| am.push(x + 10) if x < 3; x.odd? }
puts "mutate push: r=#{r.inspect} a=#{am.inspect}"

am2 = [1, 2, 3, 4, 5]
r = poly(am2).select! { |x| am2.pop if x == 2; true }
puts "mutate pop (keep): r=#{r.inspect} a=#{am2.inspect}"

am3 = [1, 2, 3, 4, 5]
r = poly(am3).select! { |x| am3.clear if x == 2; true }
puts "mutate clear (keep): r=#{r.inspect} a=#{am3.inspect}"

am4 = [1, 2, 3, 4, 5]
r = poly(am4).select! { |x| am4.clear if x == 2; false }
puts "mutate clear (drop): r=#{r.inspect} a=#{am4.inspect}"

am5 = [1, 2, 3]
r = poly(am5).select! { |x| am5.clear if x == 2; x != 1 }
puts "mutate clear after drop (keep): r=#{r.inspect} a=#{am5.inspect}"

am6 = [1, 2, 3, 4]
r = poly(am6).select! { |x| am6.replace([10]) if x == 3; x != 1 }
puts "mutate replace after drop (keep): r=#{r.inspect} a=#{am6.inspect}"

am7 = [1, 2, 3, 4, 5]
r = poly(am7).select! { |x| am7.shift if x == 2; x.odd? }
puts "mutate shift: r=#{r.inspect} a=#{am7.inspect}"

# Frozen before call
af = [1, 2, 3].freeze
begin
  poly(af).select! { |x| true }
  puts "frozen before: NO RAISE"
rescue FrozenError
  puts "frozen before: FrozenError"
end

# Block freezes self (all kept -> no raise)
af2 = [1, 2, 3]
begin
  poly(af2).select! { |x| af2.freeze if x == 2; true }
  puts "freeze all kept: ok a=#{af2.inspect}"
rescue FrozenError
  puts "freeze all kept: FrozenError"
end

# Block freezes self (drop then keep -> FrozenError)
af3 = [1, 2, 3]
begin
  poly(af3).select! { |x| af3.freeze if x == 2; x != 1 }
  puts "freeze drop+keep: NO RAISE"
rescue FrozenError
  puts "freeze drop+keep: FrozenError a=#{af3.inspect}"
end

# Block freezes self (keep, drop, freeze+drop -> FrozenError at truncate)
af4 = [1, 2, 3]
begin
  poly(af4).select! { |x| af4.freeze if x == 3; x == 1 }
  puts "freeze at truncate: NO RAISE"
rescue FrozenError
  puts "freeze at truncate: FrozenError a=#{af4.inspect}"
end

# Block freezes self + break after drop -> FrozenError
af5 = [1, 2, 3]
begin
  poly(af5).select! { |x| af5.freeze if x == 2; break if x == 2; false }
  puts "freeze+break after drop: NO RAISE"
rescue FrozenError
  puts "freeze+break after drop: FrozenError a=#{af5.inspect}"
end

# Elem#inspect with ensure + freeze + break after drop (unwind must be paused during inspect)
$insp_ensure_ran = 0
class InspectEnsureElem
  attr_reader :v
  def initialize(v); @v = v; end
  def inspect
    begin
      "E(#{@v})"
    ensure
      $insp_ensure_ran += 1
    end
  end
end
a_ie = [InspectEnsureElem.new(1), InspectEnsureElem.new(2), InspectEnsureElem.new(3)]
begin
  ret = poly(a_ie).select! { |x| if x.v == 2; a_ie.freeze; break :escaped; end; false }
  puts "freeze+break inspect ensure: NO RAISE ret=#{ret.inspect}"
rescue FrozenError => e
  puts "freeze+break inspect ensure: #{e.class} ran=#{$insp_ensure_ran} msg=#{e.message}"
end

# raise RuntimeError.new("inner"), cause: nil inside a rescue block (must keep cause == nil)
begin
  raise "outer"
rescue => _outer
  a_cn = [1, 2, 3, 4]
  begin
    poly(a_cn).select! { |x| raise RuntimeError.new("inner"), cause: nil if x == 3; x.odd? }
  rescue RuntimeError => e
    puts "raise cause:nil in rescue: msg=#{e.message} cause=#{e.cause.inspect} a=#{a_cn.inspect}"
  end
end

# Block freezes self + raises after drop -> FrozenError#cause is the block's exception
a_fc = [1, 2, 3]
begin
  poly(a_fc).select! { |x| if x == 2; a_fc.freeze; raise ArgumentError, "boom"; end; false }
rescue FrozenError => e
  puts "freeze+raise cause: #{[e.class, e.cause.class, e.cause.message].inspect} a=#{a_fc.inspect}"
end

# ---- 4. uniq { ... } ----

# Large array preserving first occurrence order
big_u = Array.new(500) { |i| i % 73 }
ru = poly(big_u).uniq { |x| x }
puts "uniq large: len=#{ru.length} first5=#{ru[0, 5].inspect} last3=#{ru[-3, 3].inspect}"

# 1 vs 1.0 distinct
u_num = [1, 1.0, 2, 2.0, 1, 1.0]
puts "uniq 1/1.0: #{poly(u_num).uniq { |x| x }.inspect}"

# NaN vs NaN distinct
u_nan = [0.0 / 0.0, 0.0 / 0.0]
r_nan = poly(u_nan).uniq { |x| x }
puts "uniq NaN: len=#{r_nan.length} both_nan=#{r_nan[0].nan? && r_nan[1].nan?}"

# Custom #hash / #eql?
$u_hashes = 0
$u_eqls = 0
class UniqKey
  attr_reader :k
  def initialize(k); @k = k; end
  def hash; $u_hashes += 1; @k % 2; end  # intentional collisions
  def eql?(o); $u_eqls += 1; o.is_a?(UniqKey) && @k == o.k; end
end
u_custom = [1, 3, 1, 2, 4, 2, 3]
ru_c = poly(u_custom).uniq { |x| UniqKey.new(x) }
puts "uniq custom: res=#{ru_c.inspect} hashes=#{$u_hashes} eqls=#{$u_eqls}"

# ---- 5. group_by { ... } single-probe via SP_PENUM_GROUP_BY ----

$gb_hashes = 0
$gb_eqls = 0
class GbKey
  attr_reader :v
  def initialize(v); @v = v; end
  def hash; $gb_hashes += 1; @v.hash; end
  def eql?(o); $gb_eqls += 1; o.is_a?(GbKey) && @v == o.v; end
end
g1 = poly([1, 2, 1, 2, 1].group_by).each { |x| GbKey.new(x) }
puts "group_by counts: keys=#{g1.keys.map(&:v).inspect} vals=#{g1.values.inspect} hashes=#{$gb_hashes} eqls=#{$gb_eqls}"

g2 = poly([1, 1.0, 2, 1, 1.0].group_by).each { |x| x }
puts "group_by 1/1.0: keys=#{g2.keys.inspect} vals=#{g2.values.inspect}"

# ---- 6. sum("") / sum([]) / sum(init) { ... } ----

# PolyArray sum("")
ps = [1]
ps.clear
ps << "hello" << " " << "world"
puts "poly sum str: #{poly(ps).sum("").inspect} frozen=#{poly(ps).sum("").frozen?}"

# StrArray sum("")
ss = ["foo", "bar", "baz"]
puts "str sum str: #{poly(ss).sum("pre:").inspect}"

# Enumerator & StrRange sum("")
puts "enum sum str: #{poly(["a", "b", "c"].each).sum("").inspect}"
puts "srange sum str: #{poly("a".."e").sum("").inspect}"

# With block: sum("") { ... } & sum([]) { ... }
puts "sum str blk: #{poly([1, 2, 3]).sum("x:") { |i| i.to_s }.inspect}"
puts "sum arr blk: #{poly([1, 2, 3]).sum([0]) { |i| [i, i * 10] }.inspect}"

# Enumerator sum([])
puts "enum sum arr: #{poly([[1, 2], [3], [4, 5]].each).sum([0]).inspect}"

# Encoding mixing
puts "enc bin+ascii: #{poly(["abc"]).sum("".b).encoding.name}"
puts "enc bin+utf8: #{poly(["\u00e9"]).sum("".b).encoding.name}"
puts "enc utf8+bin: #{poly(["\xFF".b]).sum("").encoding.name}"
p_nul = [1]; p_nul.clear; p_nul << "a\0b" << "c\0d"
r_nul = poly(p_nul).sum("")
puts "nul bytes: len=#{r_nul.bytesize} eq=#{r_nul == "a\0bc\0d"}"

# Encoding::CompatibilityError (UTF-8 + BINARY and BINARY + UTF-8)
p_enc1 = [1]; p_enc1.clear; p_enc1 << "\u00e9" << "\xFF".b
begin
  poly(p_enc1).sum("")
  puts "enc err1: NO RAISE"
rescue Encoding::CompatibilityError => e
  puts "enc err1: #{e.class}: #{e.message}"
end

p_enc2 = [1]; p_enc2.clear; p_enc2 << "\xFF".b << "\u00e9"
begin
  poly(p_enc2).sum("")
  puts "enc err2: NO RAISE"
rescue Encoding::CompatibilityError => e
  puts "enc err2: #{e.class}: #{e.message}"
end

# StrArray encoding error
s_enc = ["\u00e9", "\xFF".b]
begin
  poly(s_enc).sum("")
  puts "str enc err: NO RAISE"
rescue Encoding::CompatibilityError => e
  puts "str enc err: #{e.class}: #{e.message}"
end

# Non-String element mid-array -> TypeError, AND ordering vs encoding error
p_bad1 = ["abc", 1, "\u00e9", "\xFF".b]
begin
  poly(p_bad1).sum("")
  puts "bad1: NO RAISE"
rescue => e
  puts "bad1: #{e.class}: #{e.message}"
end

p_bad2 = ["\u00e9", "\xFF".b, 1]
begin
  poly(p_bad2).sum("")
  puts "bad2: NO RAISE"
rescue => e
  puts "bad2: #{e.class}: #{e.message}"
end

# Non-Array element mid-array in sum([]) -> TypeError
p_abad = [[1], 2, [3]]
begin
  poly(p_abad.each).sum([])
  puts "arr bad: NO RAISE"
rescue => e
  puts "arr bad: #{e.class}: #{e.message}"
end

# String subclass with custom #+
class CustomStr < String
  def +(other)
    CustomStr.new(super + "!")
  end
end
p_cs = [1]; p_cs.clear; p_cs << "a" << "b"
r_cs = poly(p_cs).sum(CustomStr.new("x"))
puts "str sub seed: #{r_cs.inspect} cls=#{r_cs.class}"
r_cs_blk = poly(["a", "b"]).sum(CustomStr.new("x")) { |s| s }
puts "str sub seed blk: #{r_cs_blk.inspect} cls=#{r_cs_blk.class}"

# Compensated Float sum(0.0) { ... } and sum(0) { ... }
puts "comp float 0.0: #{poly([1, 2, 3]).sum(0.0) { |x| x * 0.1 }}"
puts "comp float 0: #{poly([1, 2, 3]).sum(0) { |x| x * 0.1 }}"

# ---- 7. Array#sum live length when String subclass + mutates source ----

class AppendStr < String
  def initialize(s, src)
    super(s)
    @src = src
  end
  def +(other)
    @src << "b" if @src.length == 1
    AppendStr.new(super(other), @src)
  end
end

sum_app = ["a"]
r_app = poly(sum_app).sum(AppendStr.new("x", sum_app))
puts "sum str sub append: r=#{r_app.inspect} cls=#{r_app.class} src=#{sum_app.inspect}"

sum_app_mix = [1]; sum_app_mix.clear; sum_app_mix << "a"
r_app_mix = poly(sum_app_mix).sum(AppendStr.new("x", sum_app_mix))
puts "sum mix str sub append: r=#{r_app_mix.inspect} cls=#{r_app_mix.class} src=#{sum_app_mix.inspect}"

class ShrinkStr < String
  def initialize(s, src)
    super(s)
    @src = src
  end
  def +(other)
    @src.pop if @src.length > 1
    ShrinkStr.new(super(other), @src)
  end
end

sum_shr = ["a", "b", "c"]
r_shr = poly(sum_shr).sum(ShrinkStr.new("x", sum_shr))
puts "sum str sub shrink: r=#{r_shr.inspect} src=#{sum_shr.inspect}"

# Non-Array Enumerable with String subclass seed (materialized path)
puts "sum enum str sub: #{poly(["a", "b"].each).sum(CustomStr.new("x")).inspect}"

# ---- 8. Symbol arrays containing nil with select!/reject! ----

sym_nil = [:a, nil, :bb, nil, :c]
r_sn = poly(sym_nil).select! { |x| x.nil? || x == :c }
puts "sym nil select!: r=#{r_sn.inspect} a=#{sym_nil.inspect}"

sym_nil2 = [:a, nil, :bb, :c]
r_sn2 = poly(sym_nil2).reject! { |x| x == :a }
puts "sym nil reject!: r=#{r_sn2.inspect} a=#{sym_nil2.inspect}"

# ---- 9. Block-form uniq on 0/1/2+ element Arrays and Enumerables ----

class Unhashable
  def initialize(boom = true)
    @boom = boom
  end
  def hash
    raise "hash called" if @boom
    1
  end
end

u1_ran = []
r_u1 = poly([42]).uniq { |x| u1_ran << x; Unhashable.new }
puts "uniq 1-elem arr: r=#{r_u1.inspect} ran=#{u1_ran.inspect}"

r_u0 = poly([]).uniq { raise "block ran" }
puts "uniq 0-elem arr: r=#{r_u0.inspect}"

u1_frz = [42].freeze
r_u1f = poly(u1_frz).uniq { Unhashable.new }
puts "uniq 1-elem frozen: r=#{r_u1f.inspect} frozen=#{r_u1f.frozen?} same=#{r_u1f.equal?(u1_frz)}"

begin
  poly([1, 2]).uniq { Unhashable.new }
  puts "uniq 2-elem arr: NO RAISE"
rescue RuntimeError => e
  puts "uniq 2-elem arr: #{e.class}: #{e.message}"
end

u2_clr = [1, 2]
begin
  poly(u2_clr).uniq { |x| u2_clr.clear; Unhashable.new }
  puts "uniq 2-elem clear: NO RAISE"
rescue RuntimeError => e
  puts "uniq 2-elem clear: #{e.class}: #{e.message}"
end

begin
  poly([42].each).uniq { Unhashable.new }
  puts "uniq 1-elem enum: NO RAISE"
rescue RuntimeError => e
  puts "uniq 1-elem enum: #{e.class}: #{e.message}"
end

begin
  poly(1..1).uniq { Unhashable.new }
  puts "uniq 1-elem range: NO RAISE"
rescue RuntimeError => e
  puts "uniq 1-elem range: #{e.class}: #{e.message}"
end
