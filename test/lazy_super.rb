# A super from a class's own lazy, answered by Enumerable's
S = Struct.new(:a, :b) do
  def lazy
    puts "S"
    super
  end
end
l = S.new(3, 4).lazy
p l.class, l.map { |x| x + 1 }.to_a, l.first

class Up
  include Enumerable
  def each
    n = 0
    loop { yield n += 1 }
  end

  def lazy
    super.map { |x| x * 2 }
  end
end
p Up.new.lazy.first(3), Up.new.lazy.select { |x| x % 3 == 0 }.first(2)

# one super reaches the class above, whose own reaches Enumerable's
class Two
  include Enumerable
  def each
    yield 3
    yield 5
  end

  def lazy
    super.map { |x| x + 1 }
  end
end
class Three < Two
  def lazy
    super.map { |x| x * 10 }
  end
end
p Two.new.lazy.to_a, Three.new.lazy.to_a

# a super() from one with a parameter
class Opt
  include Enumerable
  def each = yield(7)

  def lazy(skip = false)
    skip ? :skipped : super()
  end
end
p Opt.new.lazy(true)

class Asked
  include Enumerable
  def each = yield(1)
  def lazy = defined?(super)
end
p Asked.new.lazy

# a lazy chain of an Array beside them
def plain = [1, 2, 3].lazy
p plain.map { |x| x + 1 }.first(2)
