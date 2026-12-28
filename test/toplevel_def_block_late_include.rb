# A mixin that runs after an instance has made the call: the call runs
# Object's method until then, and the module's from there on.
class Object
  def spread(a, *r)
    yield a
    yield r.size
    :root
  end

  def reach(a) = yield(a)

  def fixed(a) = 4
end

class Base
  def go
    seen = []
    r = spread(7, 8) { |x| seen << x }
    [seen, r]
  end

  def ret = spread(3) { |x| return x }

  def brk = spread(3) { |x| break [x] }

  def reached
    seen = []
    r = reach(1) { |x| seen << x; x }
    [seen, r]
  end

  def fixed_nil
    r = fixed(1) { |x| nil }
    r
  end

  def all = [go, ret, brk, reached, fixed_nil]
end

module Doubling
  def spread(a, *r) = yield(a * 2)

  def reach(a) = 7

  def fixed(a) = yield(a + 20)
end

class LateInclude < Base
  p new.all
  include Doubling
end

class LatePrepend < Base
  p new.all
  prepend Doubling
end

class Reopened < Base
end
p Reopened.new.all
class Reopened
  include Doubling
end

[LateInclude, LatePrepend, Reopened, Base].each { |k| p k.new.all }
