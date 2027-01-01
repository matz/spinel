# Keywords after a splat reach a method_missing as keywords, whatever count a
# builtin of the name takes.
def value(x) = x

class Missing
  def method_missing(name, *args, **opts, &block) = [name, args, opts, block&.call(4)]
  def respond_to_missing?(*) = true
  def bare_fetch(a) = fetch(*a, k: value(2))
  def run_throw(a, kw) = throw(*a, **kw)
  def run_self_sprintf(a, kw) = self.sprintf(*a, **kw)
end

BLOCK = proc { |x| x }

p Missing.new.first(*value([]), k: value(2))
p Missing.new.fetch(*value([1]), k: value(2))
a0 = value([])
a2 = value([1, 2])
p Missing.new.fetch(*a0, k: value(2))
p Missing.new.fetch(*a2, k: value(2))
m = Missing.new
p m.fetch(*a0, k: value(2))
p m.fetch(*a2, k: value(2))
p m.first(*value([]), k: value(2))
p m.bare_fetch(a0)
p m.bare_fetch(a2)
p catch(:done) { m.run_throw(value([:done, 7]), {}) }
p m.run_self_sprintf(value(["%d", 8]), {})
p m.send(:sprintf, *value(["%d", 9]), **{})
class UndefThrow < Missing
  undef_method :throw
  def go_throw(a) = throw(*a, k: value(2))
end
class LateUndefThrow < Missing
  def run_late(a, kw) = throw(*a, **kw)
end
p catch(:late) { LateUndefThrow.new.run_late(value([:late, 11]), {}) }
class LateUndefThrow
  undef_method :throw
end
class UndefSprintf
  def method_missing(name, *args, **opts, &block) = [name, args, opts, block&.call(4)]
  undef_method :sprintf
  def go_self_sprintf(a) = self.sprintf(*a, k: value(2))
end
p UndefThrow.new.go_throw(a0)
p UndefThrow.new.go_throw(a2)
p UndefSprintf.new.go_self_sprintf(a0)
p UndefSprintf.new.send(:sprintf, *a2, k: value(2))
module ModUndefFetch
  def fetch(k) = k
  undef_method :fetch
end
class SubArrModUndef < Array
  include ModUndefFetch
  def method_missing(name, *args, **opts) = [name, args, opts]
end
p SubArrModUndef.new([10, 20]).fetch(*a2, k: value(2))
class SubMissing < Missing; end
p SubMissing.new.fetch(*a2, k: value(2))
class SubArrUndef < Array
  def method_missing(name, *args, **opts) = [name, args, opts]
  undef_method :fetch
end
p SubArrUndef.new([10, 20]).fetch(*a0, k: value(2))
p SubArrUndef.new([10, 20]).fetch(*a2, k: value(2))
f = value(1.5)
p f.round(*a0, half: :even)
class SubArr < Array; end
s = SubArr.new([10, 20])
a1 = value([1])
kw = {}
p s.fetch(*a1, **kw)
p s.fetch(*value([1]), **kw)
p SubArr.new([10, 20]).fetch(*a1, **kw)
p Missing.new.first(*value([]), k: value(2), &BLOCK)
%w[first last].each do |name|
  p Missing.new.send(name, *value([]), k: value(2))
  p Missing.new.send(name, *value([1, 2]), k: value(3), &BLOCK)
end

# Receiver types that widen after the optimistic fixpoint round (nil -> object,
# builtin Array -> poly beside a rest method) keep keyword forwarding intact.
class Box
  def initialize(v) = @v = v
  def get = @v
end
class RestFirst
  def first(*r) = [:rest, r]
end
def widened_from_nil(b, a)
  r = nil
  r = b.get
  r.first(*a, k: value(4))
end
def widened_to_poly(r, *a, **k) = r.first(*a, **k)

box_m = Box.new(Missing.new)
p widened_from_nil(box_m, a0)
p widened_from_nil(box_m, a1)
p widened_to_poly([10, 20], 1)
p widened_to_poly(Box.new(RestFirst.new).get, 1, 2)
p widened_to_poly(box_m.get, 1, k: value(4))
