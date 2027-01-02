# spinel: share
# `super` in an exception class's own `==`. Two exceptions that one line raised
# for different callers are not equal: their backtraces differ. Nor is one that
# was raised equal to one that never was, and any is equal to itself.

class Err < StandardError
  def ==(o) = super
end
class Under < Err
end
class OrNil < ArgumentError
  def ==(o) = o.nil? || super
end

def boom(k = Err, text = "hi")
  raise k.new(text)
rescue StandardError => e
  e
end
def through(k) = boom(k)

x = boom
y = boom
p x == y
p y == x
p x == x
p x == Err.new("hi"), Err.new("hi") == x
p boom(Err, "a") == boom(Err, "b")

[Err, Under, OrNil].each do |k|
  a = boom(k)
  b = through(k)
  p a == b, b == a, a == a, b == b, a == nil, a == 1, a == a.message
  own = k.new("hi")
  p own == a, a == own, own == own, own == k.new("ho")
end

all = [x, y, Err.new("hi"), nil, 1]
p all.map { |o| x == o }, all.index(y), all.include?(y), [x] == [x], [x] == [y]
p x.eql?(x), x.eql?(y), x.equal?(y)

# The one object, whether the class or a rescue of a class above holds it.
begin
  raise x
rescue StandardError => e
  p e == x, x == e, e == y, y == e, e.equal?(x)
end
