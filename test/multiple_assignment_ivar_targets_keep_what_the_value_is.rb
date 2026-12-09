# Instance-variable targets of a multiple assignment take what the value
# is, not only what the method it calls returns:
# - an assignment through a writer (`K.pair = v`) is v, whatever the
#   writer returns;
# - a block's break hands the call its own value;
# - a target nested past the walk's depth bound still takes its value.
class A; def hi = "A"; end
class B; def hi = "B"; end
class C; def hi = "C"; end
class D; def hi = "D"; end

class K
  def self.pair=(v)
    return C.new, D.new if v.size > 5
    return C.new, D.new
  end

  def self.pair(x)
    return C.new, D.new if x
    yield
    return C.new, D.new
  end
end

class Writer
  def initialize = (@a, @b = K.pair = [A.new, B.new])
  def show = puts(@a.hi, @b.hi)
end

class InParens
  def initialize = (@a, @b = (K.pair = [A.new, B.new]))
  def show = puts(@a.hi, @b.hi)
end

class Broken
  def initialize = (@a, @b = K.pair(false) { break [A.new, B.new] })
  def show = puts(@a.hi, @b.hi)
end

class Plain
  def initialize = (@a, @b = K.pair(true) { })
  def show = puts(@a.hi, @b.hi)
end

class Deep
  def initialize(deep)
    if deep
      (((((((((@a, _x), _x), _x), _x), _x), _x), _x), _x), _x), _x = [[[[[[[[[[A.new, 1], 1], 1], 1], 1], 1], 1], 1], 1], 1]
    else
      @a = C.new
    end
  end
  def show = puts(@a.hi)
end

Writer.new.show
InParens.new.show
Broken.new.show
Plain.new.show
Deep.new(ARGV.empty?).show
