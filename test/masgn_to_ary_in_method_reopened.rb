class Box; def to_ary = [1, 2]; end
o = Box.new
def f(x) = (a, b = x; [a.class == Box ? :box : a, b])
p f(o)
class Box; def to_ary = [3, 4]; end
p f(o)
