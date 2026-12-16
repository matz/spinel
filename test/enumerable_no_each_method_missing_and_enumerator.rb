# An Enumerable class with no each: a method_missing that answers each
# serves Enumerable's methods, a blockless call answers an Enumerator,
# and each_slice(n) { } raises for each.

class Bag
  include Enumerable
  def method_missing(n, *a, &b)
    n == :each ? nil : super
  end
  def respond_to_missing?(n, priv = false) = n == :each || super
end

class Pairs
  include Enumerable
  def method_missing(n, *a, &b)
    if n == :each
      b.call(1, 2)
      b.call(3)
      self
    else
      super
    end
  end
end

class MorePairs < Pairs
end

class Plain
  include Enumerable
  def method_missing(n, *a, &b)
    super
  end
end

class Box
  include Enumerable
end

def t
  r = yield
  p r
rescue NoMethodError => e
  p [e.message, e.name]
end

b = Bag.new
t { b.sort }
t { b.to_a }
t { b.map { |x| x } }

pr = Pairs.new
t { pr.to_a }
t { pr.map { |x| x } }
t { pr.map { |x, y| y } }
t { pr.select { |x| x.is_a?(Integer) } }
t { pr.include?(3) }
t { MorePairs.new.min_by { |x| x.to_s } }
t { MorePairs.new.first }

t { Plain.new.sort }
t { Plain.new.map { |x| x } }

c = Box.new
t { c.each_slice(2) { } }
t { c.each_cons(1) { |x| p x } }
t { c.find_index(1) }
t { c.map.class }
t { c.select.class }
t { c.min_by.class }
t { c.each_slice(2).class }
t { c.each_with_object(p(5)).class }
e = c.map
t { e.size }
t { e.each { |x| x } }
t { e.to_a }
