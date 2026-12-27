# Kernel's raise, Integer and catch where a class of the program has a method of the name: the keywords, an exception
# method and a backtrace are read as anywhere else
class MyErr < StandardError
  def self.exception(m = nil) = new("made #{m}")
end
class H
  def exception(m = "d") = IOError.new("h #{m}")
end
class B
  def raise(*a, **k) = [:own, Kernel.raise(*a, **k)]
  def one = Kernel.raise(MyErr, "x")
  def two = Kernel.raise(H.new, "y")
  def three = Kernel.raise(MyErr, "bt", ["a:1"])
  def four = Kernel.raise(**{cause: nil})
  def five = raise(MyErr, "z")
  def six = raise(MyErr, cause: IOError.new("c"))
end
class D
  def one = raise(MyErr, "x")
  def two = raise(H.new, "y")
  def three = raise(MyErr, "bt", ["a:1"])
  def four(**k) = raise("m", **k)
end
def t(n)
  yield
rescue Exception => e
  p n, e.class, e.message, e.cause
end
b = B.new
d = D.new
t(1) { b.one }
t(2) { b.two }
t(3) { b.three }
t(4) { b.four }
t(5) { b.five }
t(6) { b.six }
t(7) { d.one }
t(8) { d.two }
t(9) { d.three }
t(10) { d.four(cause: IOError.new("q")) }
class I
  def Integer(*a, **k) = [Kernel.Integer(*a, **k)]
  def go(*a, **k) = p(Integer(*a, **k))
end
i = I.new
i.go("3")
i.go("ff", 16)
i.go("x", exception: false)
def f(*a, &b) = catch(*a, &b)
p f(:k) { throw :k, 1 }
p f { |t| throw t, 2 }
p f(:k) { 5 }
begin
  f(1, 2) { }
rescue ArgumentError => e
  p e.message
end
