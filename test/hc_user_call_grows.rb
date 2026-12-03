# A method of the program called inside a loop may grow, shrink or replace
# an array the loop reads. Such a method is not quiet, so the loop keeps no
# cached headers and reads each array as the method left it.
class Buf
  attr_reader :vals

  def initialize = (@vals = [1.0, 2.0, 3.0])

  # replaces @vals with a longer Array the first time
  def swap(i)
    @vals = [10.0, 20.0, 30.0, 40.0, 50.0] if i == 1
    i
  end

  def walk
    s = 0.0
    i = 0
    while i < @vals.size
      swap(i)
      s += @vals[i]
      i += 1
    end
    s
  end
end

#: (Array[Float] a, Float v) -> Integer
def grow(a, v)
  a << v
  a.size
end

#: (Array[Float] a) -> Integer
def shrink(a)
  a.pop
  a.size
end

#: (Array[Float] a) -> Float
def read_while_shrinking(a)
  s = 0.0
  i = 0
  while i < a.length
    shrink(a) if i == 1
    s += a[i]
    i += 1
  end
  s
end

#: (Array[Float] a, Array[Float] b) -> Float
def store_while_growing(a, b)
  s = 0.0
  4.times do |i|
    b[i] = a[i] + grow(b, 0.5)
    s += b[i]
  end
  s
end

p Buf.new.walk
p read_while_shrinking([1.0, 2.0, 3.0, 4.0, 5.0])
b = [0.0]
p store_while_growing([1.0, 2.0, 3.0, 4.0], b)
p b
