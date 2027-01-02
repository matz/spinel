# a Method kept in a container takes an empty Array literal beside the
# Integer a direct call passes
class K
  def cls(o) = o.inspect
  def two(a, b = 0) = [a, b].inspect
end

k = K.new
p k.cls(5), k.two(1, 2)

p({ a: k.method(:cls) }[:a].call([]))
p [k.method(:cls)][0].call([])
h = [k.method(:two)]
p h[0].call([], []), h[0].call([])
p [k.method(:cls)][0]
  .call([])
