# Instance-variable targets of a multiple assignment take what the value
# is, not only what the method it calls returns:
# - an assignment through a writer (`K.pair = v`) is v, whatever the
#   writer returns;
# - a block's break hands the call its own value;
# - a target nested past the walk's depth bound still takes its value,
#   also past the 64th target of a node.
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

class NestedWriter
  def initialize = ((@a, @b), _x = K.pair = [[A.new, B.new], 0])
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

class Wide
  def initialize(deep)
    if deep
      ((((((((((_x0, _x1, _x2, _x3, _x4, _x5, _x6, _x7, _x8, _x9, _x10, _x11, _x12, _x13, _x14, _x15, _x16, _x17, _x18, _x19, _x20, _x21, _x22, _x23, _x24, _x25, _x26, _x27, _x28, _x29, _x30, _x31, _x32, _x33, _x34, _x35, _x36, _x37, _x38, _x39, _x40, _x41, _x42, _x43, _x44, _x45, _x46, _x47, _x48, _x49, _x50, _x51, _x52, _x53, _x54, _x55, _x56, _x57, _x58, _x59, _x60, _x61, _x62, _x63, _x64, _x65, _x66, _x67, _x68, _x69, @a), _x), _x), _x), _x), _x), _x), _x), _x), _x), _x = [[[[[[[[[[[0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, A.new], 1], 1], 1], 1], 1], 1], 1], 1], 1], 1]
    else
      @a = C.new
    end
  end
  def show = puts(@a.hi)
end

Writer.new.show
InParens.new.show
NestedWriter.new.show
Broken.new.show
Plain.new.show
Deep.new(ARGV.empty?).show
Wide.new(ARGV.empty?).show
