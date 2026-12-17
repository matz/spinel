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
