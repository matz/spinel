# Object's methods called with a splat and a block argument on a value of more
# than one kind, in a program with a class that defines the name itself.
class Own
  def itself(*a, &b) = [:itself, a, b&.call(1)]
  def dup(*a, &b) = [:dup, a, b&.call(1)]
  def freeze(&b) = [:freeze, b&.call(1)]
end
def f(r, b, l) = r.itself(*l, &b)
def g(r, b, l)
  x = l.size > 5 ? 3 : l
  r.dup(*x, &b)
end
def h(r, b, l) = r.freeze(*l, &b)
def show
  p yield
rescue ArgumentError => e
  puts e.message
end
[[1, 2], "s", 3, nil, :a].each do |r|
  [proc { |x| x }, :to_s, nil].each { |b| show { f(r, b, []) }; show { g(r, b, []) }; show { h(r, b, []) } }
end
