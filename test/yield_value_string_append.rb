# A block that ends in an append to a String answers that String, also where
# the append's receiver is another append, or an instance variable, a global
# or a constant, and the yield's value is kept as a String.

LOG = +"log"
$g = +"g"

def twice
  r = yield 1
  r = yield 2
  r
end

class Writer
  def initialize
    @b = +"i"
  end

  def chain
    out = +"("
    s = twice { |x| out << x.to_s << "," }
    s << "end"
    p s, s.equal?(out)
  end

  def grouped
    out = +"("
    s = twice { |x| (out << "a") << x.to_s << 33 }
    s << "end"
    p s, s.equal?(out)
  end

  def after_mutator
    out = +"(a"
    s = twice { |x| out.swapcase! << x.to_s }
    s << "end"
    p s, s.equal?(out)
    s = twice { |x| out.concat("-", x.to_s) << "," }
    p s, s.equal?(out)
  end

  def ivar
    s = twice { |x| @b << x.to_s }
    s << "!"
    p s, s.equal?(@b)
    s = twice { |x| @b << x.to_s << "," }
    p s, s.equal?(@b)
  end

  def outer
    s = twice { |x| $g << x.to_s }
    s << "!"
    p s, s.equal?($g)
    s = twice { |x| LOG << x.to_s << "," }
    s << "!"
    p s, s.equal?(LOG)
  end

  # the value is dropped
  def dropped
    out = +""
    twice { |x| out << x.to_s << "," }
    p out
  end
end

w = Writer.new
w.chain
w.grouped
w.after_mutator
w.ivar
w.outer
w.dropped
