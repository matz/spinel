# A builtin class method called on a boxed Class value in a parameter's
# default.
def id(v) = v
id("s")
def r(n = id(Integer).sqrt(81)) = n
p r
p r(4)
def b(n = id(File).basename("/a/b")) = n
p b
def l(n = [Integer, 1][0].sqrt(49)) = n
p l
def kw(x, k: id(Integer).sqrt(16)) = [x, k]
p kw(1)
p kw(1, k: 0)
class Calc
  def self.go(n = id(Integer).sqrt(25)) = n
  def m(a = [Integer, 1][0].sqrt(100)) = a
end
p Calc.go
p Calc.new.m
