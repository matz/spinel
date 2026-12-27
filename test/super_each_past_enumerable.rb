# Enumerable has no each of its own: a super from the each of a class that
# includes it runs the superclass's each, wherever the include stands.
class Source
  def each
    yield 1
    yield 2
    :done
  end
end

class Bare < Source
  include Enumerable
  def each
    super
    yield 3
  end
end
Bare.new.each { |x| p x }
p Bare.new.to_a, Bare.new.map { |x| x * 2 }, Bare.new.include?(3)

class Late < Source
  def each
    return to_enum(:each) unless block_given?
    super
  end
  include Enumerable
end
p Late.new.each { |x| p x }
p Late.new.each.to_a, Late.new.first(1), Late.new.inject(:+)

class Middle < Source
  include Enumerable
  def each
    super
    yield 3
  end
end
class Below < Middle
  def each
    yield 0
    super
  end
end
Below.new.each { |x| p x }

class Stepped
  def each(from, to)
    while from <= to
      yield from
      from += 1
    end
    self
  end
end
class Handed < Stepped
  include Enumerable
  def each(from = 4, to = 6) = super
end
Handed.new.each { |x| p x }
Handed.new.each(8, 9) { |x| p x }

module Loud
  def each
    puts "loud"
    super
  end
end
class Through < Source
  include Enumerable
  include Loud
end
Through.new.each { |x| p x }

# (a name Enumerable does have still stands ahead of the superclass's)
class Counted
  def count = :superclass
  def each
    yield 7
  end
end
class Ahead < Counted
  include Enumerable
  def count = super
  def each = super
end
p Ahead.new.count
