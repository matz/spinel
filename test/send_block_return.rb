# a return, break, next or throw in a block leaves as written when the method
# given the block hands it on through send to one that keeps its &block
class C
  def m(&b) = [b ? b.call : nil]
  def two(x, &b) = [x, b.call(x)]
  def s(n, &b) = send(n, &b)
  def ps(n, &b) = public_send(n, &b)
  def us(n, &b) = __send__(n, &b)
  def sa(n, *a, &b) = send(n, *a, &b)
  def lit(&b) = send(:m, &b)
  def deep(n, &b) = s(n, &b)
  def y = [yield]
end
def ret(c) = c.s(:m) { return 1 }
p ret(C.new)
def pret(c) = c.ps(:m) { return 2 }
p pret(C.new)
def uret(c) = c.us(:m) { return 3 }
p uret(C.new)
def lret(c) = c.lit { return 4 }
p lret(C.new)
def dret(c) = c.deep(:m) { return 5 }
p dret(C.new)
def aret(c) = c.sa(:two, 6) { |v| return v }
p aret(C.new)
def yret(c) = c.s(:y) { return 7 }
p yret(C.new)
p C.new.s(:m) { break 8 }
p C.new.s(:m) { next 9 }
p C.new.lit { break 10 }
p C.new.deep(:m) { break 11 }
p catch(:t) { C.new.s(:m) { throw :t, 12 } }
def locals(c)
  n = 0
  c.s(:m) { n += 1 }
  c.lit { n += 10 }
  c.s(:y) { n += 100 }
  n
end
p locals(C.new)
def after(c)
  r = c.s(:m) { 13 }
  c.s(:m) { return r + [1] }
  :not_reached
end
p after(C.new)
def ens(c)
  c.s(:m) { return 14 }
ensure
  p :ensured
end
p ens(C.new)
p 15
