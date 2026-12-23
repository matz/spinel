def iter
  yield
end
y = iter { @g = 5 }
p y
y2 = iter { $g = 5 }
p y2
y3 = iter { @f = 1.5 }
p y3
y4 = iter { @s = "str" }
p y4
y5 = iter { @a = [1, 2] }
p y5
class C
  @@c = nil
  def run
    v = iter2 { @@c = 7 }
    w = iter2 { @x = :sym }
    [v, w, @@c, @x]
  end
  def iter2
    yield
  end
end
p C.new.run
y6 = iter { @n = nil }
p y6
@m = "x"
y7 = iter { @m = 3 }
p y7
p @g, $g, @f, @s, @a, @m
def it2(c)
  yield c
end
y = iter { z = 5 }
p y
a = it2(true) { |c| next 1 if c; @g = 5 }
b = it2(false) { |c| next 1 if c; @g = 5 }
p a, b
def fw(&blk) = blk.call
p fw { @q = 9 }
p [1, 2].map { |v| @r = v * 2 }
