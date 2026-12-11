# Data#with, boxed Struct#[], and super in self.new with versioned/late/custom initialize.

# 1. Typed and boxed Data#with before and after a late `def initialize`,
#    including String keys before the custom initialize is defined.
P = Data.define(:a, :b)
d = P.new(1, 2)
bx = [d, "s"][0]
p d.with("a" => 5)
p bx.with(a: 6)
class P
  def initialize(a:, b:)
    super(a: a * 10, b: b)
  end
end
p d.with(a: 7)
p bx.with(a: 8)
begin
  bx.with("a" => 9)
rescue ArgumentError => e
  puts "p-str: #{e.message}"
end

# 2. Typed and boxed Data#with with a redefined `initialize` (multiple versions).
Q = Data.define(:x, :y) do
  def initialize(x:, y:)
    super(x: x + 1, y: y)
  end
end
q0 = Q.new(x: 1, y: 2)
def bump_q(obj)
  obj.with(x: 10)
end
p bump_q(q0)
p bump_q([q0, "s"][0])
class Q
  def initialize(x:, y:)
    super(x: x + 100, y: y)
  end
end
p bump_q(q0)
p bump_q([q0, "s"][0])

# 3. Boxed Data#with with custom keyword-only initialize: nullable Int param,
#    required non-member keyword, unknown member + unknown keyword, String key.
R = Data.define(:a, :b) do
  def initialize(a:, b:, tag: "ok")
    super(a: a.nil? ? 0 : a + 1, b: b)
  end
end
r0 = R.new(a: 1, b: 2)
rx = [r0, "z"][0]
p rx.with(a: nil)
p rx.with(a: 10)
begin
  rx.with("a" => 5)
rescue ArgumentError => e
  puts "r-str: #{e.message}"
end

M = Data.define(:a, :b) do
  def initialize(a:, req:)
    super(a: a, b: req)
  end
end
m0 = M.new(a: 1, req: 2)
mx = [m0, "z"][0]
begin
  mx.with(a: 3)
rescue ArgumentError => e
  puts "m-miss: #{e.message}"
end
begin
  mx.with(a: 3, req: 4, z: 9)
rescue ArgumentError => e
  puts "m-unk: #{e.message}"
end

# 4. Boxed Struct#[] with keyword_init, splat, and versioned `def S.[]` beside `def self.new`.
SK = Struct.new(:a, :b, keyword_init: true)
SP = Struct.new(:x, :y) do
  def self.new(*args)
    [:custom_new, args]
  end
end
def install_sp_aref
  def SP.[](*args)
    [:override_aref, args]
  end
end
ks = [SK, SP]
p ks[0][a: 1, b: 2]
sargs = [3, 4]
p ks[1][*sargs]
install_sp_aref
p ks[1][*sargs]
p ks[1][5, 6]
p SP.new(7, 8)

# 5. Bare `super` in `def self.new(a)` with fixed positional param and versioned
#    optional-parameter `initialize`, including subclass inheritance.
class Base
  attr_reader :v
  def initialize(a, b = 10)
    @v = a + b
  end
  def self.new(a)
    super
  end
end
class Sub < Base; end
make_pair = -> { [Base.new(1).v, Sub.new(2).v] }
p make_pair.()
class Base
  def initialize(a, b = 100)
    @v = a + b
  end
end
p make_pair.()

# 6. Boxed Data#with non-member defaults: hoisted literal, self-reading default,
#    and lazy side-effect default skipped when overridden.
$dw_log = []
WD = Data.define(:a, :b) do
  def initialize(a:, b:, extra: [a, b], tag: self.class.name, lazy: ($dw_log << :ran; 0))
    super(a: extra.size + lazy, b: tag)
  end
end
wd0 = WD.new(a: 1, b: "init")
wdx = [wd0, "z"][0]
p wdx.with(a: 3)
p $dw_log
p wdx.with(a: 3, lazy: 7)
p $dw_log

# 7. Builtin Data#initialize super(**kw) mixed String + Symbol last-key-wins.
MK = Data.define(:a, :b) do
  def initialize(**kw)
    super(**kw)
  end
end
p MK.new("a" => 2, :a => 1, :b => 3)
p MK.new(:a => 1, "a" => 2, :b => 3)

# 8. Boxed Struct#[] with private :new, nested other_cls.new in keyword arg,
#    and keyword widening a previously Integer-typed member.
$box_calls = 0
class BoxVal
  attr_reader :v
  def initialize(v)
    $box_calls += 1
    @v = v
  end
end
SK2 = Struct.new(:a, :b, keyword_init: true)
class << SK2
  private :new
end
p SK2[a: 1, b: 2]
ks2 = [SK2, BoxVal]
other_cls = [BoxVal, SK2][0]
p ks2[0][a: other_cls.new(42).v, b: 2]
p $box_calls
p ks2[0][a: "hi", b: 3]

# 9. Bare `super` in `def self.new(a = nil)` with nullable Int (sp_oint) and
#    versioned `initialize`.
class OptInt
  attr_reader :v
  def initialize(a = nil) = @v = a.nil? ? -1 : a + 1
  def self.new(a = nil) = super
end
mk_opt = -> { [OptInt.new.v, OptInt.new(5).v] }
p mk_opt.()
class OptInt
  def initialize(a = nil) = @v = a.nil? ? -2 : a + 10
end
p mk_opt.()

# 10. Empty-container evidence in boxed Data#with with custom initialize.
D_empty = Data.define(:a) do
  def initialize(a:)
    super(a: a)
  end
end
de1 = D_empty.new(a: 1)
xe1 = [de1, 0][0]
p xe1.with(a: []).a

# 11. Boxed keyword [] construction dispatches by initialize version.
D_aref = Data.define(:a) do
  def initialize(a:)
    super(a: a)
  end
end
def build_aref(k)
  k[a: 3]
end
ka = [D_aref, 0][0]
p build_aref(ka).a
class D_aref
  def initialize(a:)
    super(a: a * 10)
  end
end
p build_aref(ka).a

# 12. Typed Data#with omitted keyword default reading self on non-latest version.
D_self = Data.define(:a, :b) do
  def initialize(a:, b: nil, tag: self.class.name)
    super(a: a, b: tag)
  end
end
class SelfCaller
  def call_with(d)
    d.with(a: 2)
  end
end
ds1 = D_self.new(a: 1)
p SelfCaller.new.call_with(ds1).b
class D_self
  def initialize(a:, b: nil, tag: "v2")
    super(a: a, b: tag)
  end
end
p D_self.new(a: 1).with(a: 2).b

# 13. Data#with with empty runtime override hash returns receiver without calling initialize.
$empty_with_cnt = 0
D_noop = Data.define(:a) do
  def initialize(a:)
    $empty_with_cnt += 1
    super(a: a + 1)
  end
end
dn1 = D_noop.new(a: 1)
h_nil = {}
rn1 = dn1.with(**h_nil)
p [rn1.equal?(dn1), rn1.a, $empty_with_cnt]
xn1 = [dn1, 0][0]
rn2 = xn1.with(**h_nil)
p [rn2.equal?(dn1), rn2.a, $empty_with_cnt]
class D_noop
  def initialize(a:)
    $empty_with_cnt += 10
    super(a: a + 10)
  end
end
def with_noop(o, h)
  o.with(**h)
end
rn3 = with_noop(dn1, h_nil)
p [rn3.equal?(dn1), rn3.a, $empty_with_cnt]
rn4 = with_noop(xn1, h_nil)
p [rn4.equal?(dn1), rn4.a, $empty_with_cnt]

# 14. Data#with omitted keyword default whose prelude references `self` (`tag: [self, 0]`).
$d_tag_seen = nil
D_tag = Data.define(:a) do
  def initialize(a:, tag: [self, 0])
    $d_tag_seen = [tag[0].equal?(self), tag[1]]
    super(a: a)
  end
end
dt1 = D_tag.new(a: 1)
dt2 = dt1.with(a: 2)
p [dt2.a, $d_tag_seen]

# 15. Boxed Struct#[] with `**h` forwarding as positional Hash to initialize(x).
S_kwpos = Struct.new(:a) do
  def initialize(x)
    super(x)
  end
end
S_kwpos.new(1)
k_kwpos = [S_kwpos, 0][0]
h_kwpos = { a: "x" }
p k_kwpos[**h_kwpos].a

# 16. Data#with multiple omitted defaults: strict declaration order and GC root lifetime across defaults.
$d_mdef_log = []
$d_mdef_res = nil
D_mdef = Data.define(:a) do
  def initialize(a:, tag: (GC.start; [self, ($d_mdef_log << :tag; 0)]), extra: (GC.start; [self, ($d_mdef_log << :extra; 1)]))
    $d_mdef_res = [tag[0].equal?(self), tag[1], extra[0].equal?(self), extra[1]]
    super(a: a)
  end
end
dm1 = D_mdef.new(a: 1)
$d_mdef_log.clear
dm2 = dm1.with(a: 2)
p [dm2.a, $d_mdef_log, $d_mdef_res]

# 17. Data#with explicit keyword evaluation order: out-of-order array-literal
#     keywords run in source order before omitted defaults (even defaults
#     declared earlier), with GC roots held across explicit args and defaults,
#     duplicate keys (last wins), and ** splats.
$d_kwo_log = []
$d_kwo_defs = nil
D_kwo = Data.define(:a, :b) do
  def initialize(lead: (GC.start; $d_kwo_log << :lead; [self, 10]), a:, b:, tail: (GC.start; $d_kwo_log << :tail; [self, 20]))
    $d_kwo_defs = [lead[0].equal?(self), lead[1], tail[0].equal?(self), tail[1]]
    super(a: a, b: b)
  end
end
dk0 = D_kwo.new(a: [1], b: [2])
$d_kwo_log.clear
dk1 = dk0.with(b: [($d_kwo_log << :b; GC.start; 3)], a: [($d_kwo_log << :a; GC.start; 2)])
p [dk1.a, dk1.b, $d_kwo_log, $d_kwo_defs]
$d_kwo_log.clear
dk2 = dk0.with(b: [($d_kwo_log << :b1; 8)], a: [($d_kwo_log << :a; 4)], b: [($d_kwo_log << :b2; 5)])
p [dk2.a, dk2.b, $d_kwo_log, $d_kwo_defs]
$d_kwo_log.clear
h_kwo = { a: [9] }
dk3 = dk0.with(b: [($d_kwo_log << :b; 6)], **($d_kwo_log << :sp; h_kwo))
p [dk3.a, dk3.b, $d_kwo_log, $d_kwo_defs]
