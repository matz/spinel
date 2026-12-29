# `new` with a block, and `[]`, on a boxed class beside Struct classes, where
# an initialize that yields comes from a def, an include, a prepend, a
# define_method or a super that runs later.
P = Struct.new(:a, :b)

class Plain
  def initialize(a, b) = @v = [a, b]
  attr_reader :v
end

class Kid < Plain; end
class Mixed < Plain; end
class Ahead < Plain; end
class Made < Plain; end
class Gone < Plain; end

module Yields
  def initialize(a, b) = @v = [:mixin, yield(b)]
end

def pick(i) = [P, Plain, Kid, Mixed, Ahead, Made, Gone, [10, 20, 30]][i]

def made(i, &b)
  o = pick(i).new(1, 2, &b)
  o.is_a?(P) ? o.to_a : o.v
end

def at(i) = pick(i)[0, 2]

def show
  p (0..6).map { |i| made(i) { |x| x * 10 } }
  p at(7), at(0).to_a
end

show

class Kid
  def initialize(a, b) = @v = [:kid, yield(a)]
end
show

class Mixed
  include Yields
end
class Ahead
  prepend Yields
end
show

class Made
  define_method(:initialize) { |a, b, &k| @v = [:made, k.call(a)] }
end
class Gone
  def initialize(a, b)
    super
    @v << yield(a)
  end
end
show
