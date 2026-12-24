# A `**` that turns out empty, given to the call of a Method of a builtin that
# takes no keywords (Array#push, #concat), passes nothing, as on the method's
# own call: `**self` of an object whose to_hash is empty, and `**h` of {}.
class C
  def initialize = @a = [1]
  def to_hash = {}
  def go(h)
    @a.method(:push).call(2, **self)
    @a.method(:push).call(3, **h)
    p [].method(:concat).call(**h)
    p @a
  end
end
C.new.go({})
