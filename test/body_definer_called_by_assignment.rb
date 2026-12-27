# A class method that redefines a method takes effect when only an assignment calls it: a target of a multiple
# assignment, an operator's, a rescue's.
class A
  def m = "A"
  def self.cfg=(v)
    define_method(:m) { "new" }
    nil
  end
end
class B < A
  def m = "B"
end
def show_m = puts([A.new.m, B.new.m].join(" "))
show_m
x, B.cfg = 1, 2
show_m
A.cfg, x = x, 3
show_m
p x

class C
  @n = 1
  def o = "C"
  def self.n = @n
  def self.n=(v)
    define_method(:o) { "new" }
    @n = v
  end
end
def show_o = puts(C.new.o)
show_o
C.n += 1
show_o
p C.n

class D
  def q = "D"
  def self.err=(e)
    define_method(:q) { e.message }
    nil
  end
end
def show_q = puts(D.new.q)
show_q
begin
  raise "raised"
rescue => D.err
end
show_q
