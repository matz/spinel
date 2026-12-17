# A bare call that forwards a block, in a method a subclass inherits, runs
# the subclass's own method of the name when self is that subclass: spliced
# for a Child receiver, it ran the base's.
class Base
  def keep(&b) = b.call
  def relay(&b) = keep(&b)
  def each_twice = [yield(1), yield(2)]
  def twice(&b) = each_twice(&b)
end

class Child < Base
  def keep(&b) = (@saved = b; :kept)
  def saved = @saved
end

class Yielder < Base
  def keep = [:yielder, yield]
  def each_twice = [yield(10)]
end

class Grand < Child
end

p Base.new.relay { 1 }
c = Child.new
p c.relay { 2 }
p c.saved.call
p Yielder.new.relay { 3 }
p Grand.new.relay { 4 }
p Base.new.twice { |x| x * 2 }
p Yielder.new.twice { |x| x * 2 }
p Child.new.twice { |x| x + 1 }

# ... and past a forwarder (`...`, `&`) a block literal still reaches the
# method the subclass runs.
class Fwd
  def outer = relay { |x| yield x }
  def relay(...) = keep(...)
  def keep = yield(1)
  def outer2 = relay2 { |x| x * 10 }
  def relay2(&) = keep(&)
end

class FwdChild < Fwd; end

class FwdOver < Fwd
  def keep = yield(5)
end

class FwdPlain < Fwd
  def keep(&b) = :plain
end

[FwdChild, FwdOver, FwdPlain].each do |k|
  p [k.new.outer { |x| x + 1 }, k.new.outer2]
end
