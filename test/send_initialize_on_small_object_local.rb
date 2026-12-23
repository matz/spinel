# An explicit send of initialize to a small object held in a local runs
# initialize again on that object, which every reference to it sees.

class Foo
  def initialize(code)
    @code = code
  end
  attr_reader :code
end

foo = Foo.new(1)
foo.send(:initialize, 2)
p foo.code

same = foo
foo.__send__(:initialize, 3)
p foo.code, same.code

class Pair
  def initialize(a, b)
    @a = a
    @b = b
  end
  def sum = @a + @b
end

pair = Pair.new(1, 2)
pair.send("initialize", 10, 20)
p pair.sum

def reset(o)
  o.send(:initialize, 7)
  nil
end
reset(foo)
p foo.code, same.code
