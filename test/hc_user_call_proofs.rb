# A loop whose read would be proved in range, or whose walk's length would
# be fixed, if nothing ran in it: a method of the program called inside it
# may cut the array below the index (the read then answers nil), or grow
# the array an `each` walks (the walk then reaches the new elements).
# Neither proof holds across such a call.
#: (Array[Float] a, Integer n) -> Integer
def cut(a, n)
  a.pop(a.size - n)
  a.size
end

#: (Array[Float] a, Float v) -> Integer
def grow(a, v)
  a << v
  a.size
end

#: (Array[Float] a) -> Float
def read_after_cut(a)
  s = 0.0
  i = 0
  while i < a.length
    cut(a, i) if i == 2
    x = a[i]
    s += x.nil? ? 100.0 : x
    i += 1
  end
  s
end

#: (Array[Float] a) -> Float
def walk_growing(a)
  s = 0.0
  a.each do |x|
    s += x
    grow(a, x + 1.0) if a.size < 6
  end
  s
end

p read_after_cut([1.0, 2.0, 3.0, 4.0, 5.0])
p walk_growing([1.0, 2.0])
