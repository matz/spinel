$g = +"G"
def gg(b = $g)
  yield
  b
end
p gg($g) { $g << "x" }
p gg { $g << "y" }
@i = +"I"
def ii(a = @i)
  yield
  a
end
p ii(@i) { @i << "J" }
p ii { @i << "K" }
class C
  @@c = +"C"
  def self.cc(a = @@c)
    yield
    a
  end
  def self.run = cc { @@c << "!" }
end
p C.run
K = +"K"
def kc(a = K)
  yield
  a
end
p kc { K << "?" }
l = +"L"
def ll(a)
  yield
  a
end
p ll(l) { l << "*" }
