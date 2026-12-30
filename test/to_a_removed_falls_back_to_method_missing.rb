# A class whose to_a is removed, undefined, or not yet defined falls back to
# method_missing (and respond_to_missing? when defined) for splats and Array(),
# matching CRuby.
def spread(x) = [*x]
def spread_boxed(x)
  y = [x, 1][0]
  [*y]
end

class Removed
  def to_a = [:own]
  def method_missing(name, *args)
    if name == :to_a
      puts "mm Removed"
      return [:mm_removed]
    end
    super
  end
end

r = Removed.new
p [:rm_before, spread(r), spread_boxed(r), Array(r)]
class Removed
  remove_method :to_a
end
p [:rm_after, spread(r), spread_boxed(r), Array(r)]

class Undefed
  def to_a = [:own]
  def method_missing(name, *args)
    return [:mm_undef] if name == :to_a
    super
  end
end

u = Undefed.new
p [:undef_before, spread(u), spread_boxed(u)]
class Undefed
  undef_method :to_a
end
p [:undef_after, spread(u), spread_boxed(u)]

class DefLater
  def method_missing(name, *args)
    return [:mm_before_def] if name == :to_a
    super
  end
end

dl = DefLater.new
p [:later_before, spread(dl), spread_boxed(dl)]
class DefLater
  def to_a = [:def_later]
end
p [:later_after, spread(dl), spread_boxed(dl)]

class GuardedRtm
  def initialize(ok) = @ok = ok
  def to_a = [:own]
  def respond_to_missing?(name, include_private = false)
    puts "rtm #{name} #{include_private}" if name == :to_a
    name == :to_a && @ok
  end
  def method_missing(name, *args)
    return [:mm_rtm] if name == :to_a
    super
  end
end

g1 = GuardedRtm.new(true)
g2 = GuardedRtm.new(false)
p [:rtm_before, spread(g1), spread(g2)]
class GuardedRtm
  remove_method :to_a
end
p [:rtm_after, spread(g1), spread(g2).map(&:class), spread_boxed(g1), spread_boxed(g2).map(&:class)]

class FallsThrough
  def to_a = [:own]
  def method_missing(name, *args)
    super
  end
end

f = FallsThrough.new
p [:fall_before, spread(f)]
class FallsThrough
  remove_method :to_a
end
p [:fall_after, spread(f).map(&:class), spread_boxed(f).map(&:class)]

class BadReturn
  def to_a = [:own]
  def method_missing(name, *args)
    return 42 if name == :to_a
    super
  end
end

b = BadReturn.new
p [:bad_before, spread(b)]
class BadReturn
  remove_method :to_a
end
begin
  spread(b)
rescue TypeError => e
  p [:bad_after, e.class]
end

class EnumRm
  include Enumerable
  def each
    yield 10
    yield 20
  end
  def to_a = [:own]
  def method_missing(name, *args)
    return [:mm_enum_rm] if name == :to_a
    super
  end
end

er = EnumRm.new
p [:enum_rm_before, spread(er), spread_boxed(er), Array(er)]
class EnumRm
  remove_method :to_a
end
p [:enum_rm_after, spread(er), spread_boxed(er), Array(er)]

class EnumDefLater
  include Enumerable
  def each
    yield 100
    yield 200
  end
  def method_missing(name, *args)
    return [:mm_enum_later] if name == :to_a
    super
  end
end

el = EnumDefLater.new
p [:enum_later_before, spread(el), spread_boxed(el), Array(el)]
class EnumDefLater
  def to_a = [:own_later]
end
p [:enum_later_after, spread(el), spread_boxed(el), Array(el)]

class EnumUndef
  include Enumerable
  def each
    yield 1
  end
  def to_a = [:own]
  def method_missing(name, *args)
    return [:mm_enum_undef] if name == :to_a
    super
  end
end

eu = EnumUndef.new
p [:enum_undef_before, spread(eu), Array(eu)]
class EnumUndef
  undef_method :to_a
end
p [:enum_undef_after, spread(eu), spread_boxed(eu), Array(eu)]

class HashLater
end

def to_h_conv(x) = Hash(x)

hl = HashLater.new
begin
  p [:hash_later_before, to_h_conv(hl)]
rescue TypeError => e
  p [:hash_later_before, e.class]
end
class HashLater
  def to_hash = { 9 => 10 }
end
p [:hash_later_after, to_h_conv(hl)]

# Live guarded to_a returning a retained typed Array preserves identity & shared mutation
class LiveIdentity
  def initialize = @items = [1]
  def to_a = @items
  def items = @items
end

li = LiveIdentity.new
a1 = Array(li)
a2 = Kernel.Array(li)
p [:id_before, a1.equal?(li.items), a2.equal?(li.items)]
a1 << 2
a2 << 3
p [:id_mut, li.items]
class LiveIdentity
  remove_method :to_a
end
p [:id_after, Array(li).map(&:class), Kernel.Array(li).map(&:class)]

# Overridden respond_to? delegating to super denies :to_a once removed
class SuperRespondTo
  def to_a = [:own]
  def respond_to?(name, include_all = false) = super
  def method_missing(name, *args)
    return [:mm_super_rt] if name == :to_a
    super
  end
end

srt = SuperRespondTo.new
p [:super_rt_before, spread(srt), spread_boxed(srt), Array(srt)]
class SuperRespondTo
  remove_method :to_a
end
p [:super_rt_after, spread(srt).map(&:class), spread_boxed(srt).map(&:class), Array(srt).map(&:class)]

# Overridden respond_to? explicitly denying :to_a suppresses method_missing after removal
class DenyRespondTo
  def to_a = [:own]
  def respond_to?(name, include_all = false)
    return false if name == :to_a
    super
  end
  def method_missing(name, *args)
    return [:mm_denied] if name == :to_a
    super
  end
end

drt = DenyRespondTo.new
class DenyRespondTo
  remove_method :to_a
end
p [:deny_rt_after, spread(drt).map(&:class), spread_boxed(drt).map(&:class), Array(drt).map(&:class)]

# Positive respond_to_missing? lets NoMethodError from method_missing's super propagate
class RtmRaises
  def to_a = [:own]
  def respond_to_missing?(name, include_private = false) = name == :to_a
  def method_missing(name, *args) = super
end

rr = RtmRaises.new
p [:rtm_raise_before, spread_boxed(rr)]
class RtmRaises
  remove_method :to_a
end
begin
  p [:rtm_raise_after, spread_boxed(rr)]
rescue NoMethodError => e
  p [:rtm_raise_after, e.class]
end

# Hash#== probe consults respond_to_missing?(:to_hash) before late to_hash is defined
class HashEqRtm
  def respond_to_missing?(name, include_private = false) = name == :to_hash
  def ==(other) = true
end

he = HashEqRtm.new
p [:hash_eq_rtm_before, ({} == he)]
class HashEqRtm
  def to_hash = {}
end
p [:hash_eq_rtm_after, ({} == he)]

# Hash#== probe invokes overridden 1-arg respond_to?(:to_hash) before late to_hash
class HashEqRtOneArg
  def respond_to?(name) = name == :to_hash
  def ==(other) = true
end

he1 = HashEqRtOneArg.new
p [:hash_eq_rt1_before, ({} == he1)]
class HashEqRtOneArg
  def to_hash = {}
end
p [:hash_eq_rt1_after, ({} == he1)]

# Late denying respond_to? must not take effect before its definition executes
class LateDenyRt
  def to_a = [:own]
  def method_missing(name, *args)
    name == :to_a ? [:mm_late_rt] : super
  end
end
class LateDenyRt
  remove_method :to_a
end

ldr = LateDenyRt.new
p [:late_rt_before, spread_boxed(ldr)]
class LateDenyRt
  def respond_to?(name, include_all = false) = false
end
p [:late_rt_after, spread_boxed(ldr).map(&:class)]

# Late denying respond_to_missing? must not take effect before its definition executes
class LateDenyRtm
  def to_a = [:own]
  def method_missing(name, *args)
    name == :to_a ? [:mm_late_rtm] : super
  end
end
class LateDenyRtm
  remove_method :to_a
end

ldrm = LateDenyRtm.new
p [:late_rtm_before, spread_boxed(ldrm)]
class LateDenyRtm
  def respond_to_missing?(name, include_all = false) = false
end
p [:late_rtm_after, spread_boxed(ldrm).map(&:class)]

# Late approving respond_to? with super-raising method_missing: swallowed before, raises after
class LateApproveRtRaise
  def to_a = [:own]
  def method_missing(name, *args) = super
end
class LateApproveRtRaise
  remove_method :to_a
end

lar = LateApproveRtRaise.new
p [:late_approve_before, spread_boxed(lar).map(&:class)]
class LateApproveRtRaise
  def respond_to?(name, include_all = false) = true
end
begin
  p [:late_approve_after, spread_boxed(lar)]
rescue NoMethodError => e
  p [:late_approve_after, e.class]
end

# Hash#== with late respond_to?(:to_hash) must not probe before respond_to? is defined
class HashEqLateRt
  def ==(other) = true
end

hel = HashEqLateRt.new
p [:hash_eq_late_rt_before, ({} == hel)]
class HashEqLateRt
  def respond_to?(name) = name == :to_hash
end
p [:hash_eq_late_rt_mid, ({} == hel)]
class HashEqLateRt
  def to_hash = {}
end
p [:hash_eq_late_rt_after, ({} == hel)]

# Overridden respond_to? must still be probed before a later undef_method / remove_method
class UndefRtLater
  def to_a = [:own]
  def respond_to?(name, include_all = false) = false
  def method_missing(name, *args)
    name == :to_a ? [:mm_undef_rt] : super
  end
end
class UndefRtLater
  remove_method :to_a
end

url = UndefRtLater.new
p [:undef_rt_before, spread_boxed(url).map(&:class)]
class UndefRtLater
  undef_method :respond_to?
end
p [:undef_rt_after, spread_boxed(url)]

class RemoveRtLater
  def to_a = [:own]
  def respond_to?(name, include_all = false) = false
  def method_missing(name, *args)
    name == :to_a ? [:mm_remove_rt] : super
  end
end
class RemoveRtLater
  remove_method :to_a
end

rrl = RemoveRtLater.new
p [:remove_rt_before, spread_boxed(rrl).map(&:class)]
class RemoveRtLater
  remove_method :respond_to?
end
p [:remove_rt_after, spread_boxed(rrl)]

# Redefined respond_to? (true -> false -> undef_method) must dispatch to the active version
class RedefUndefRt
  def to_a = [:own]
  def respond_to?(name, include_all = false) = true
  def method_missing(name, *args)
    name == :to_a ? [:mm_redef_rt] : super
  end
end
class RedefUndefRt
  remove_method :to_a
end

rur = RedefUndefRt.new
p [:redef_rt_v1, spread_boxed(rur)]
class RedefUndefRt
  def respond_to?(name, include_all = false) = false
end
p [:redef_rt_v2_explicit, rur.respond_to?(:to_a, true)]
p [:redef_rt_v2, spread_boxed(rur).map(&:class)]
class RedefUndefRt
  undef_method :respond_to?
end
p [:redef_rt_v3_undef, spread_boxed(rur)]

# Redefined respond_to? (false -> true -> undef_method) with NO explicit .respond_to? call
class RedefUnreachedRt
  def to_a = [:own]
  def respond_to?(name, include_all = false) = false
  def method_missing(name, *args)
    name == :to_a ? [:mm_unreached_rt] : super
  end
end
class RedefUnreachedRt
  remove_method :to_a
end

ru = RedefUnreachedRt.new
p [:redef_unreached_v1, spread_boxed(ru).map(&:class)]
class RedefUnreachedRt
  def respond_to?(name, include_all = false) = true
end
p [:redef_unreached_v2, spread_boxed(ru)]
class RedefUnreachedRt
  undef_method :respond_to?
end
p [:redef_unreached_v3_undef, spread_boxed(ru)]
