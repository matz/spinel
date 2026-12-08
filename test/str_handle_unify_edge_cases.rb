# Regression cases for canonical String handle representation.

# 1. User-defined compound operator taking a String parameter (local and ivar).
class StrAcc
  attr_reader :buf
  def initialize(s)
    @buf = s
  end
  def +(s)
    s << "!"
    StrAcc.new(@buf + s)
  end
end

class StrAccBox
  attr_reader :acc
  def initialize(s)
    @acc = StrAcc.new(s)
  end
  def add(s)
    @acc += s
  end
end

acc = StrAcc.new(+"hi:")
tmp = +"go"
acc += tmp
p acc.buf
p tmp

box = StrAccBox.new(+"iv:")
tmp2 = +"run"
box.add(tmp2)
p box.acc.buf
p tmp2

# 2. Method#receiver on a String receiver consumed as a String handle.
def recv_mut(s)
  m = s.method(:upcase)
  r = m.receiver
  r << "!"
  r
end

ms = +"abc"
p recv_mut(ms)
p ms

# 3. Boxed object with #to_str into String operations; object without raises TypeError.
class HasToStr
  def initialize(v)
    @v = v
  end
  def to_str
    @v
  end
end

class NoToStr
end

def store_from_poly(arr)
  out = +"init"
  arr.each do |x|
    out.replace(x)
  end
  out
end

p store_from_poly([+"a", HasToStr.new(+"from_to_str")])

def store_bad(arr)
  out = +"init"
  out.replace(arr[1])
  out
rescue TypeError
  "type_error"
end

p store_bad([+"a", NoToStr.new])

# 4. String rest parameter receiving an unresolved missing-method call.
def collect_strs(*xs)
  yield xs
end

def missing_rest_arg
  collect_strs(+"ok") { |xs| xs.length }
  collect_strs(1.no_such_method_xyz) { |xs| xs.length }
rescue NoMethodError
  :no_method
end

p missing_rest_arg

# 5. Exception accessor with Object fallback consumed as a String handle.
class Object
  def path
    +"obj_path"
  end
end

def exc_path_handle(e)
  s = e.path
  s << "!"
  s
end

p exc_path_handle(RuntimeError.new("boom"))

# 6. Multiple assignment into a String attr_accessor from a boxed value.
class Labeled
  attr_accessor :label
  def initialize
    @label = +"start"
  end
end

def assign_attr_masgn(obj, xs)
  obj.label, n = xs[0], 7
  [obj.label, n]
end

lbl = Labeled.new
p assign_attr_masgn(lbl, [+"updated", 99])

# 7. Boxed `when` matcher and custom `self.===` with String subject.
class PrefixMatch
  def initialize(p)
    @p = p
  end
  def ===(s)
    s.start_with?(@p)
  end
end

class ClassPrefix
  def self.===(s)
    s.end_with?("!")
  end
end

def match_str(subj, pat)
  case subj
  when pat
    :pat
  when ClassPrefix
    :cls
  else
    :none
  end
end

pats = [PrefixMatch.new("he"), "other"]
p match_str("hello", pats[0])
p match_str("boom!", pats[0])
p match_str("nope", pats[1])

# 8. Boxed receiver setsockopt arm receiving String handle locals.
class FakeSock
  def setsockopt(level, opt, val)
    [level, opt, val]
  end
end

def call_sockopt(io_or_fake, lvl, opt, val)
  io_or_fake.setsockopt(lvl, opt, val)
end

sock_list = [FakeSock.new, $stdout]
lvl = +"SOL"
opt = +"OPT"
val = +"VAL"
p call_sockopt(sock_list[0], lvl, opt, val)

# 9. Sibling and single-implementation class-method calls returning poly String
#    consumed as a handle.
class SibStrBase
  def self.raw(flag)
    flag ? +"sib" : 123
  end
  # @rbs () -> String
  def self.take_raw
    raw(true)
  end
  def self.run_sibling
    s = take_raw
    s << "!"
    s
  end
end

class SibStrSub < SibStrBase
end

p SibStrBase.run_sibling
p SibStrSub.run_sibling
sib_cls = SibStrSub.new
s_single = sib_cls.class.take_raw
s_single << "?"
p s_single

# 10. Boxed dispatch hoisting defaults for nilable Integer and Float parameters.
class HoistIntBox
  def m(seed, a = (Object.new; nil), b = [])
    [seed, a, b]
  end
end

class HoistIntOther
  def m(seed, a = 1, b = [])
    [seed, a, b]
  end
end

hi = HoistIntBox.new
hi.m(0, 7)
hi.m(0, nil)
p [hi, HoistIntOther.new][0].m(1)

class HoistFltBox
  def m(seed, a = (Object.new; nil), b = [])
    [seed, a, b]
  end
end

class HoistFltOther
  def m(seed, a = 1.5, b = [])
    [seed, a, b]
  end
end

hf = HoistFltBox.new
hf.m(0, 2.5)
hf.m(0, nil)
p [hf, HoistFltOther.new][0].m(2)

# 11. Splatting a typed Array[String] into a block with *rest and trailing post
#     String parameters preserves handle identity.
def splat_yield_str(arr)
  yield(*arr)
end

sp_strs = [+"a", +"b", +"c", +"d"]
splat_yield_str(sp_strs) do |first, *mid, last|
  first << "1"
  mid[0] << "2"
  last << "3"
  p [first, mid, last]
end
p sp_strs

# 12. String#replace / String#prepend where argument conversion reassigns the
#     receiver ivar and triggers GC before the write completes.
class ReplaceReassign
  attr_reader :s
  def initialize
    @s = +"old"
  end
  def to_str
    @s = +"rebound"
    GC.start
    300.times { +"alloc_pressure" }
    GC.start
    +"replacement"
  end
  def run_replace
    @s.replace(self)
    @s
  end
  def run_prepend
    @s.prepend(self)
    @s
  end
end

p ReplaceReassign.new.run_replace
p ReplaceReassign.new.run_prepend
rr_rep = ReplaceReassign.new
rr_rep_orig = rr_rep.s
rr_rep.run_replace
p [rr_rep_orig, rr_rep.s]
rr_pre = ReplaceReassign.new
rr_pre_orig = rr_pre.s
rr_pre.run_prepend
p [rr_pre_orig, rr_pre.s]

# 13. Multiple assignment from a typed Array[String] into String constants.
masgn_strs = [+"const_a", +"const_b"]
STR_MA_A, STR_MA_B = masgn_strs
STR_MA_A << "!"
p [STR_MA_A, STR_MA_B, masgn_strs]

# 14. Array pattern matching against a String-returning #deconstruct raises TypeError.
class BadStrDeconstruct
  def deconstruct
    +"not_an_array"
  end
end

begin
  case BadStrDeconstruct.new
  in [x, y]
    p [:unexpected, x, y]
  end
rescue TypeError
  p :deconstruct_type_error
end

# 15. Multi-statement parenthesized sequence spilling a native String handle tail.
def paren_spill_handle(i)
  s = +"x"
  p((nil; [s, s][i] || "fallback"))
  p((nil; (nil; [s, s][i] || "fallback")))
  r1 = (nil; [s, s][i] || "fallback")
  r2 = (nil; (nil; [s, s][i] || "fallback"))
  [r1, r2, r1.equal?(s), r2.equal?(s)]
end

p paren_spill_handle(0)

# 16. Yielding super with conditional return inside nested logical expr before raise.
class SuperRetBase
  def pick(flag)
    yield
    flag && (return "ok")
    raise "boom"
  end
end

class SuperRetSub < SuperRetBase
  def pick(flag)
    super { 0 } || "fallback"
  end
end

p SuperRetSub.new.pick(true)

# 17. Compound ivar op-assign evaluates receiver before operand #to_str rebinds ivar.
class RebindAcc
  attr_reader :buf
  def initialize(s)
    @buf = s
  end
  def +(s)
    RebindAcc.new(@buf + s)
  end
end

class RebindToStr
  def initialize(owner)
    @owner = owner
  end
  def to_str
    @owner.rebind!
    GC.start
    +"arg"
  end
end

class RebindAccOwner
  attr_reader :acc
  def initialize
    @acc = RebindAcc.new(+"orig:")
  end
  def rebind!
    @acc = RebindAcc.new(+"rebound:")
  end
  def apply_str(s)
    @acc += s
    @acc.buf
  end
  def apply_boxed(xs)
    @acc += xs[0]
    @acc.buf
  end
end

p RebindAccOwner.new.apply_str(+"plain")
owner = RebindAccOwner.new
p owner.apply_boxed([RebindToStr.new(owner), 1])

# 18. Bound logical-handle receiver in block gsub!.
gs = "aba".dup
p((gs || "x").gsub!(/a/) { gs.length; "z" })
p gs

# 19. Boxed String spliced or filled into a String Array preserves String identity.
sp_arr = [+"old"]
sp_s = +"keep"
sp_box = [sp_s, 1]
sp_arr[0, 1] = sp_box[0]
sp_s << "!"
sp_fill_arr = [+"old2"]
sp_s2 = +"fill"
sp_box2 = [sp_s2, 2]
sp_fill_arr.fill(sp_box2[0], 0, 1)
sp_s2 << "?"
p [sp_arr[0], sp_s, sp_arr[0].equal?(sp_s),
   sp_fill_arr[0], sp_s2, sp_fill_arr[0].equal?(sp_s2)]

# 20. Internal-goto expansions (rescue/retry, loop break, pattern match) before
# a diverging unresolved call still count as diverging in typed slots/ternaries.
def diverge_after_retry_ter(ok, u)
  n = 0
  ok ? 42 : (begin; n += 1; raise "e" if n == 1; rescue; retry; end; u.no_such_xyz)
end

def diverge_after_break_ter(ok, u)
  ok ? 42 : ([1, 2, 3].each { |x| break x if x == 2 }; u.no_such_xyz)
end

def diverge_after_pm_ter(v, ok, u)
  ok ? 42 : (case v; in [a, b]; a; else; 0; end; u.no_such_xyz)
end

def diverge_after_retry_str(ok, u)
  n = 0
  s = +"a"
  if !ok
    s = (begin; n += 1; raise "e" if n == 1; rescue; retry; end; u.no_such_xyz)
  end
  s << "!"
end

p [diverge_after_retry_ter(true, Object.new),
   diverge_after_break_ter(true, Object.new),
   diverge_after_pm_ter([1, 2], true, Object.new),
   diverge_after_retry_str(true, Object.new)]

begin
  diverge_after_retry_str(false, Object.new)
rescue NoMethodError
  p :retry_diverge_nomethod
end

# 21. Combined internal rescue/retry goto and escaping conditional return in super.
class SuperRetryRetBase
  def pick(flag)
    yield
    n = 0
    begin
      n += 1
      raise "e" if n == 1
    rescue
      retry
    end
    flag && (return "ok:#{n}")
    raise "boom:#{n}"
  end
end

class SuperRetryRetSub < SuperRetryRetBase
  def pick(flag)
    super(flag) { 0 } || "fallback"
  end
end

p SuperRetryRetSub.new.pick(true)
begin
  SuperRetryRetSub.new.pick(false)
rescue RuntimeError => e
  p e.message
end

# 22. Unrolled define_method with class << x: body opens a new scope while
# singleton-class expression stays in the enclosing scope.
class DmScTarget
  def tag; :base; end
end

class DmScHost
  %w[a b].each do |n|
    define_method("def_sclass_#{n}") do
      [defined?(class << n; end), defined?(class << n.upcase; end), n]
    end
  end

  [1, 2].each do |n|
    define_method("sclass_body_#{n}") do
      class << self
        n = 99
        p n
      end
      n
    end
  end

  [1, 2].each do |n|
    define_method("sclass_local_#{n}") do
      x = DmScTarget.new
      class << x
        def tag; :sing; end
      end
      [x.tag, n]
    end
  end
end

dm_sc = DmScHost.new
p [dm_sc.def_sclass_a, dm_sc.def_sclass_b]
p [dm_sc.sclass_body_1, dm_sc.sclass_body_2]
p [dm_sc.sclass_local_1, dm_sc.sclass_local_2]

# 23. String <=> holds receiver handle across RHS mutation that grows buffer
# and even when RHS rebinds the receiver local.
cmp_s = +"a"
p(cmp_s <=> (cmp_s << ("z" * 40); cmp_s))
cmp_s2 = +"a"
p(cmp_s2 <=> (cmp_s2 << ("z" * 40); cmp_s2 = +"a"; "az"))
cmp_nil = nil
p [cmp_nil <=> "a", "a" <=> cmp_nil, cmp_nil <=> cmp_nil]

# 24. String attr/cvar/gvar/const assignments from boxed String/nil keep
# handle identity and nil, and storing a boxed non-String never calls #to_str.
class ToStrSpy
  attr_reader :calls
  def initialize
    @calls = 0
  end
  def to_str
    @calls += 1
    +"from_spy"
  end
end

class SlotAssignBox
  attr_accessor :tag
  @@cv = +"init_cv"
  def initialize
    @tag = +"init_iv"
  end
  def self.set_cv(xs)
    @@cv = xs[0]
    @@cv
  end
end

$str_slot_gv = +"init_gv"
def set_str_slot_gv(xs)
  $str_slot_gv = xs[0]
  $str_slot_gv
end

sb = SlotAssignBox.new
s_attr = +"attr_v"
sb.tag = [s_attr, 1][0]
s_attr << "!"
s_cv = +"cv_v"
cv_r = SlotAssignBox.set_cv([s_cv, 1])
s_cv << "!"
s_gv = +"gv_v"
gv_r = set_str_slot_gv([s_gv, 1])
s_gv << "!"
s_const = +"const_v"
SLOT_ASSIGN_CONST = [s_const, 1][0]
s_const << "!"
p [sb.tag, sb.tag.equal?(s_attr), cv_r, cv_r.equal?(s_cv), gv_r, gv_r.equal?(s_gv),
   SLOT_ASSIGN_CONST, SLOT_ASSIGN_CONST.equal?(s_const)]
sb.tag = [nil, 1][0]
p [sb.tag, SlotAssignBox.set_cv([nil, 1]), set_str_slot_gv([nil, 1])]

spy = ToStrSpy.new
spy_arr = [spy, 1]
sb.tag = spy_arr[0]
cv_spy = SlotAssignBox.set_cv(spy_arr)
gv_spy = set_str_slot_gv(spy_arr)
SLOT_ASSIGN_SPY_CONST = spy_arr[0]
p [sb.tag.equal?(spy), cv_spy.equal?(spy), gv_spy.equal?(spy), SLOT_ASSIGN_SPY_CONST.equal?(spy), spy.calls]



