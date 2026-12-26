# Hash#merge! and #update with an object that answers #to_hash merge the
# Hash it answers: a typed receiver takes keys of other classes.
class W
  def initialize(h) = @h = h
  def to_hash = @h
end
class V
  def to_hash = ARGV.size > 5 ? 1 : { 1 => 2.5 }
end
g = { a: 1 }
g.update(W.new({ "k" => 2 }), { c: 3 })
p g
h = { a: 1 }
h.merge!(W.new({ a: 5 })) { |k, x, y| x + y }
p h
i = { a: 1 }
i.update(V.new)
p i, i[1]
@j = { s: "x" }
@j.merge!(W.new({ [1] => :v }))
p @j
k = { a: 1 }
k.send((ARGV.empty? ? :merge! : :itself), W.new({ "z" => 0 }))
p k
