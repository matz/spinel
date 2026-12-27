# spinel: int64
# An Integer turned into a Bignum for a `new` is a fresh object, and the
# constructor allocates before initialize stores it.
class K
  attr_reader :v
  def initialize(v) = @v = v
end

class Kw
  attr_reader :v
  def initialize(v:) = @v = v
end

class Mixed
  attr_reader :v, :w
  def initialize(w, v:) = (@v = v; @w = w)
end

class Parent
  attr_reader :v
  def initialize(v) = @v = v
end

class Child < Parent
  def initialize(v) = super
end

def check(objs)
  200.times { |i| "z#{i}" * 3 }
  p objs.each_with_index.count { |o, i| o.v == i }
end

check((0...300).map { |i| K.new(i) })
check((0...300).map { |i| Kw.new(v: i) })
check((0...300).map { |i| Mixed.new(1, v: i) })
check((0...300).map { |i| K.send(:new, i) })
check((0...300).map { |i| Child.new(i) })
big = 2**70
p K.new(big).v, Kw.new(v: big).v, Mixed.new(2, v: big).v, Child.new(big).v
