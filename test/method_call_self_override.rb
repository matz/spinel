# `method(:t).call` on self runs a subclass's override with arguments of its own types.
class B
  def t(x) = x
  def run = method(:t).call("a")
  def held
    m = method(:t)
    m.call([1])
  end
  def brackets = method(:t)[:s]
  def yielded = method(:t) === 1.5
  def proc_run = method(:t).to_proc.call({a: 1})
  def two(a, b = 2) = [a, b]
  def run2 = method(:two).call("x")
end
class C < B
  def t(x) = x
  def two(a, b = 3) = [a, b]
end
class D < C
  def t(x) = [x, x]
  def two(*a) = a
end
p C.new.t(1), D.new.t(2), C.new.two(1, 2), D.new.two(3)
[B, C, D].each do |k|
  o = k.new
  p o.run, o.held, o.brackets, o.yielded, o.proc_run, o.run2
end
