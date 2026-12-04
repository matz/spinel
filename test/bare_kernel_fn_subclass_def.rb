# A bare call of a Kernel function in a method of a class whose subclass
# defines the name runs the subclass's def on its instances and Kernel's
# function on the others, as CRuby's lookup of self's class does.
class C
  def go2 = format("%d", 2)
  def shout(s) = puts(s)
end
class D < C
  def format(*) = "sub"
end
class E < D
end
class F < C
  def puts(s) = "own #{s}"
end
p D.new.go2
p C.new.go2
p E.new.go2
p F.new.shout("x")
C.new.shout("kernel puts")
