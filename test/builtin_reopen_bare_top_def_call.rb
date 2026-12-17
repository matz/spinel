# A method added to a reopened builtin exception or Thread calls a top-level
# def receiverless: Object's private method, which the bare call reaches.
def id(v) = v
def tag2(x, y = 1) = [x, y]
class StandardError
  def foo = id("x")
  def bar = tag2(message.size)
end
class Thread
  def baz = tag2(:t, 2)
end
class KeyError
  def qux = [id(1), message]
end
p TypeError.new("seed").foo
p StandardError.new.foo
p ArgumentError.new("abc").bar
p Thread.current.baz
p KeyError.new("k").qux
begin
  Integer("zz")
rescue => e
  p e.foo, e.bar
end
