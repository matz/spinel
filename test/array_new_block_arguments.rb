# spinel: gc-stress
p Array.new(2, (puts :evaluated; 1)) { |i| i }
begin
  Array.new(-1, (puts :fill; 0)) { |i| i }
rescue => e
  p e.message
end

class Count
  def to_int
    puts :convert
    2
  end
end
p Array.new(Count.new, (puts :fill; 0)) { |i| i }

a = [1, 2]
b = Array.new(a) { puts :ignored; "wrong" }
b << 3
p a, b
p Array.new([]) { puts :ignored; 1 }

def build(x)
  Array.new(x) { |i| i * 2 }
end
p build(2)
p build(["a", "b"])

class ArrayOrSize
  def to_ary = [8, 9]
  def to_int = 3
end
p Array.new(ArrayOrSize.new)
p Array.new(ArrayOrSize.new) { |i| i }
p Array.new(ArrayOrSize.new, 0) { |i| i }

def from_index(n, xs)
  Array.new(n) { |i| xs[i] }
end
p from_index(4, [1, 2])
p from_index([3, 5], [1, 2])
p Array.new(3) { |i| next "abc" if i == 1; i }

class SizeOnly
  def to_ary
    puts :try_array
    nil
  end
  def to_int = 2
end
p Array.new(SizeOnly.new) { |i| i }

class Items < Array
end
items = Items.new([1])
p Array.new(items) { |i| i }
