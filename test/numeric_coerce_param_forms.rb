# A number's operator asks its operand for coerce, whichever way that method takes its argument.
def t = (p yield; 0)
x = [7, 7.5][ARGV.size]
class C0
  def coerce(...) = pair(...)
  def pair(o) = [o, 2]
end
b = C0.new
t { 7.div(b) }
t { 7 + b }
t { 7.0 * b }
t { 7.divmod(b) }
t { 7 <=> b }
t { 7 > b }
t { 7.fdiv(b) }
t { 7 % b }
t { 7 - b }
t { 7 / b }
t { 7 ** b }
t { 7.modulo(b) }
t { 7.remainder(b) }
t { 7.0.div(b) }
t { 7.0.divmod(b) }
t { 7.0 <= b }
t { 7.quo(b) }
t { x + b }
t { x.div(b) }
t { x.divmod(b) }
class C1
  def coerce(*a) = pair(*a)
  def pair(o) = [o, 2]
end
b = C1.new
t { 7.div(b) }
t { 7 + b }
t { 7.0 * b }
t { 7.divmod(b) }
t { 7 <=> b }
t { x + b }
t { x.div(b) }
class C2
  def coerce(*a, **k, &b) = pair(*a, **k, &b)
  def pair(o) = [o, 2]
end
b = C2.new
t { 7.div(b) }
t { 7 + b }
t { 7.0 * b }
t { 7.divmod(b) }
t { 7 <=> b }
t { x + b }
t { x.div(b) }
class C3
  def coerce(o, &b) = pair(o, &b)
  def pair(o) = [o, 2]
end
b = C3.new
t { 7.div(b) }
t { 7 + b }
t { 7.0 * b }
t { 7.divmod(b) }
t { 7 <=> b }
t { x + b }
t { x.div(b) }
class M
  attr_reader :n
  def initialize(n) = @n = n
  def coerce(*a) = [M.new(a[0]), self]
  def +(o) = M.new(n + o.n)
  def *(o) = n * o.n
end
p (5 + M.new(3)).n, 5 * M.new(4)
class Y
  def coerce(*a) = yield(a)
end
begin; p 5 + Y.new; rescue LocalJumpError => e; puts e.message; end
