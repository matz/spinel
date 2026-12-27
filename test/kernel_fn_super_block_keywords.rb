# ...of a function that takes a block, or keywords an empty `**` of which passes nothing.
class A
  def loop(&b) = super(&b)
  def loop2 = loop { break 5 }
  def catch(t, &b) = super(t, &b)
  def throw(*a) = super(*a)
  def c = catch(:x) { throw :x, 9 }
  def Integer(*a, **k) = super(*a, **k)
  def Float(x, **k) = super(x, **k)
  def i = [Integer("12"), Integer("zz", exception: false), Integer("ff", 16), Float("1.5"), Float("q", exception: false)]
  def String(x) = super
  def Array(x) = super(x)
  def s = [String(3), Array(nil), Array(1..3)]
  def system(*a, **k) = super(*a, **k)
  def sy = system("true")
  def sleep(*a) = super(*a)
  def sl = sleep(0)
  def srand(*a) = super(*a)
  def sr = [srand(5), srand(6)].last
  def warn(*a) = super(*a)
  def w = warn
end
a = A.new
p a.loop2, a.c, a.i, a.s, a.sy, a.sl, a.sr, a.w

class Ak
  def loop = super
  def l
    n = 0
    loop { n += 1; break n if n > 3 }
  end
  def catch(*) = super
  def c = catch(:x) { throw :x, 9 }
end
p Ak.new.l, Ak.new.c

class Kp
  def puts(*a, **k) = super(*a, **k)
  def p(*a, **k) = super
  def go
    puts 1
    p 2
    p 3, a: 1
  end
  def lit(*a, **k) = Kernel.puts(*a, **k)
end
Kp.new.go
Kp.new.lit 5
