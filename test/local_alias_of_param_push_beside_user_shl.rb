# A `<<` onto a local that holds a parameter widens the Array the caller
# passes, as one onto the parameter does, where the program defines a `<<`
# of its own on another class.
def add(items)
  list = items
  list << :x if items.is_a?(Array)
  p list
end
add([1, 2])
add(1..3)
def add2(items)
  list = items
  list << 2.5 unless items.is_a?(String)
  p list
end
add2([1, 2])
add2("s")
add2(Foo2 = Struct.new(:n) { def <<(x) = (self.n = x; self) }.new(0))

class Foo
  def <<(x) = 0
end
