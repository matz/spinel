# A program class's shift and bit operators, whose parameter never-run code
# may set to another type, called on a block parameter.
class M
  def >>(n)
    n = "x" if ARGV.size > 99
    n
  end
  def <<(n)
    n = "y" if ARGV.size > 99
    [:shl, n]
  end
  def &(n)
    n = :z if ARGV.size > 99
    [:and, n]
  end
  def |(n) = [:or, n]
  def ^(n)
    n = 1.5 if ARGV.size > 99
    [:xor, n]
  end
end
[M.new].each { |m| p(m >> 1) }
[M.new].each { |m| p(m << 2) }
[M.new].each { |m| p(m & 3) }
[M.new].each { |m| p(m | "s") }
[M.new].each { |m| p(m ^ 4) }
[M.new, 8].each { |m| p(m >> 1) }
[M.new, 8].each { |m| p(m << 1) }
a = []
[a, M.new].each { |m| p(m << 5) }
p a
m = M.new
p(m >> 6)
# an operator aliased to a method whose parameter is a rest
class W
  def initialize = @out = []
  def write(*strs)
    @out.concat(strs)
    strs.size
  end
  alias << write
  attr_reader :out
end
w = W.new
[w, 1].each { |x| p(x << 7) }
p w.out
w << "a"
p w.out
