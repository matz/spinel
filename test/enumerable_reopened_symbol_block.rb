# A Symbol block on a call that runs ahead of a reopening of Enumerable gets
# what the builtin's method passes it, not what the reopening's yields.
class Bag
  include Enumerable
  def each
    yield 3
    yield 1
    self
  end
end

def show
  p yield
rescue ArgumentError, NoMethodError => e
  puts "#{e.class}: #{e.message}"
end

def odds(e) = e.select(&:odd?)
def texts(e) = e.map(&:to_s)
def less(e) = e.reduce(&:-)

2.times do
  show { odds(Bag.new) }
  show { texts(Bag.new) }
  show { less(Bag.new) }
end
show { Bag.new.select(&:odd?) }
show { Bag.new.map(&:to_s) }
show { { a: 1 }.reduce(&:-) }

module Enumerable
  def select = [:sel, yield(1, 2)]
  def map = [:m, yield(4, 5)]
  def reduce = [:r, yield(7)]
end

show { odds(Bag.new) }
show { texts(Bag.new) }
show { less(Bag.new) }
show { Bag.new.select(&:odd?) }
show { Bag.new.map(&:to_s) }
show { { a: 1 }.reduce(&:-) }
