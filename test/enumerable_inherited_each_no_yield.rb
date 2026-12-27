# An #each that never yields and comes from a superclass or a module still
# gives a class that includes Enumerable its methods: over nothing.
class Base
  def each = [1, 2]
end

class FromSuper < Base
  include Enumerable
end

class Deeper < FromSuper
end

class Yields < FromSuper
  def each
    yield 3
    yield 1
    self
  end
end

module Silent
  def each = nil
end

class FromModule
  include Enumerable
  include Silent
end

module Both
  include Enumerable

  def each = nil
end

class FromBoth
  include Both
end

class Mixed
  include Enumerable
end

class OwnEach < Mixed
  def each = :own
end

def ask(o)
  p o.to_a, o.map { |x| x }, o.first, o.first(2), o.include?(1), o.count, o.sort
  p o.each_slice(2).to_a, o.inject(:+), o.min, o.sum, o.to_h { |x| [x, x] }
  p o.each_with_index.to_a, o.select { |x| x }, o.reduce(5) { |a, b| a + b }
  p o.entries, o.each_entry.to_a, o.min_by { |x| x }, o.lazy.map { |x| x }.to_a
end

p FromSuper.new.to_a, FromSuper.new.map { |x| x }, FromSuper.new.first, FromSuper.new.include?(1)
p FromSuper.new.count, FromSuper.new.sort, FromSuper.new.each_slice(2).to_a
p Deeper.new.to_a, Deeper.new.inject(:+), Deeper.new.each
p Yields.new.to_a, Yields.new.sort, Yields.new.min
p FromModule.new.to_a, FromModule.new.inject(:+), FromModule.new.min
p FromBoth.new.to_a, FromBoth.new.count, FromBoth.new.group_by { |x| x }
p OwnEach.new.to_a, OwnEach.new.max, OwnEach.new.each
[FromSuper.new, Deeper.new, Yields.new, FromModule.new, FromBoth.new, OwnEach.new].each { |o| ask(o) }

begin
  Base.new.to_a
rescue NoMethodError => e
  puts e.message
end
