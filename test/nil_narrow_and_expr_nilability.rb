# Regression tests for unified nil-guard predicates and expression nilability.

# 1. Safe-navigation predicates (`&.nil?`, `&.==`, `&.!`) evaluate to nil (falsy)
#    when the receiver is nil, so their falsy branch MUST NOT assume non-nil.
def safe_nav_int(flag)
  x = flag ? 7 : nil
  a = unless x&.nil?
        x.nil? ? :still_nil : x + 1
      else
        :else
      end
  b = unless x&.==(nil)
        x.nil? ? :still_nil : x + 2
      else
        :else
      end
  c = if x&.!
        :truthy
      else
        x.nil? ? :still_nil : x + 3
      end
  [a, b, c]
end

p safe_nav_int(true)
p safe_nav_int(false)

def safe_nav_param(p)
  return :early if p&.nil?
  p.nil? ? :fell_through_nil : p.upcase
end

p safe_nav_param("hi")
p safe_nav_param(nil)

def maybe_time(flag)
  flag ? Time.at(1000) : nil
end

def safe_nav_time(flag)
  t = maybe_time(flag)
  unless t&.nil?
    t.nil? ? :nil_time : t.to_i
  else
    :else_time
  end
end

p safe_nav_time(true)
p safe_nav_time(false)

# 2. Predicate RHS writing the guarded local must not leave the local treated as non-nil.
class Box
  attr_reader :v
  def initialize(v)
    @v = v
  end
end

def rhs_clobber_and(flag)
  x = flag ? Box.new(10) : nil
  if x && (x = nil; true)
    x.nil? ? :clobbered : x.v
  else
    :skipped
  end
end

def rhs_clobber_or(flag)
  x = flag ? Box.new(20) : nil
  unless x.nil? || (x = nil; false)
    x.nil? ? :clobbered : x.v
  else
    :skipped
  end
end

p rhs_clobber_and(true)
p rhs_clobber_and(false)
p rhs_clobber_or(true)
p rhs_clobber_or(false)

# 3. Type-split argument nilability: begin/rescue/else can yield nil; `x || lit` cannot.
def ts_probe(x)
  if x.is_a?(Integer)
    x + 1
  else
    :not_int
  end
end

def run_ts(flag)
  v1 = begin
         raise "boom" if flag
         10
       rescue
         nil
       end
  v2 = begin
         10
       rescue
         20
       else
         flag ? nil : 30
       end
  maybe = flag ? nil : 5
  v3 = maybe || 42
  [ts_probe(v1), ts_probe(v2), ts_probe(v3)]
end

p run_ts(true)
p run_ts(false)

# 4. Unified nil-guard predicate forms across narrow_nil_guard_params,
#    narrow_nil_guard_locals, and nn_cond.
def guard_unless(s)
  return "none" unless s
  s.upcase
end

def guard_yoda(s)
  return "none" if nil == s
  s.downcase
end

def guard_ne(s)
  return "none" unless nil != s
  s.reverse
end

def guard_pair(a, b)
  return "missing" if a.nil? || b.nil?
  "#{a.upcase}:#{b.downcase}"
end

p [guard_unless("ok"), guard_unless(nil)]
p [guard_yoda("OK"), guard_yoda(nil)]
p [guard_ne("abc"), guard_ne(nil)]
p [guard_pair("hi", "BYE"), guard_pair("hi", nil), guard_pair(nil, "BYE")]

def guard_time_forms(flag)
  t = maybe_time(flag)
  r1 = (t != nil) ? t.to_i : -1
  r2 = (nil != t) ? t.to_i : -2
  r3 = (t.is_a?(::Time)) ? t.to_i : -3
  [r1, r2, r3]
end

p guard_time_forms(true)
p guard_time_forms(false)

def nn_assign_and_isa(flag)
  src = flag ? 9 : nil
  a = if (x = src)
        x + 1
      else
        0
      end
  b = if src.is_a?(::Integer)
        src + 2
      else
        0
      end
  [a, b]
end

p nn_assign_and_isa(true)
p nn_assign_and_isa(false)

# 5. Constant aliases to Kernel/NilClass must NOT be treated as excluding nil.
KernAlias = Kernel
NilAlias = NilClass

def mod_alias_guard(flag)
  x = flag ? Box.new(5) : nil
  a = if x.is_a?(KernAlias)
        x.nil? ? :was_nil : x.v
      else
        :not_mod
      end
  b = if x.is_a?(NilAlias)
        x.nil? ? :was_nil : x.v
      else
        :not_nil_cls
      end
  [a, b]
end

p mod_alias_guard(true)
p mod_alias_guard(false)

# 6. ivar presence with branching non-nil writes and print-arg safety.
class PresenceCheck
  def initialize(flag)
    @a = flag ? "yes" : "no"
    @b = (flag ? nil : "fallback") || "default"
    @seen_before_c = nil
    @c = 1
  end

  def summary
    [defined?(@a), defined?(@b), defined?(@c), @a, @b, @c]
  end
end

p PresenceCheck.new(true).summary
p PresenceCheck.new(false).summary

# 7. Non-constant ConstantPathNode parents in is_a?: argument mutation and dynamic NilClass.
module DynMod
  class Foo
    attr_reader :v
    def initialize(v) = (@v = v)
  end
end

module DynNilHolder
  DynBar = NilClass
end
def get_dyn_nil_holder = DynNilHolder

def dyn_parent_mutate(flag)
  x = flag ? DynMod::Foo.new(42) : nil
  if x.is_a?((x = nil; DynMod)::Foo)
    x.nil? ? :mutated_to_nil : x.v
  else
    :not_foo
  end
end

def dyn_parent_nilclass(flag)
  x = flag ? 7 : nil
  if x.is_a?(get_dyn_nil_holder::DynBar)
    x.nil? ? :dynamic_nil : x + 1
  else
    :not_bar
  end
end

p dyn_parent_mutate(true)
p dyn_parent_mutate(false)
p dyn_parent_nilclass(true)
p dyn_parent_nilclass(false)

# 8. Lexically shadowed builtin constant path (File::Stat = NilClass).
module ShadowFileHost
  module File
    Stat = NilClass
  end
  def self.check(flag)
    x = flag ? 7 : nil
    if x.is_a?(File::Stat)
      x.nil? ? :shadow_nil : x + 1
    else
      :not_stat
    end
  end
end

p ShadowFileHost.check(true)
p ShadowFileHost.check(false)

# 9. User-defined is_a? mutating a captured local inside a nil guard.
$isa_cb = nil
class MutTarget
  def is_a?(k)
    $isa_cb.call if $isa_cb
    k == MutTarget
  end
end

def captured_isa_mutate
  x = MutTarget.new
  $isa_cb = -> { x = nil }
  r = if x.is_a?(MutTarget)
        x.nil? ? :clobbered_by_isa : :still_obj
      else
        :not_target
      end
  $isa_cb = nil
  r
end

p captured_isa_mutate
