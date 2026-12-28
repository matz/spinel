# `store` on a block parameter that holds a Hash first and an object with its
# own `store` later: each answers with its own method.
class Shelf
  def initialize = @kept = []
  def store(k, v)
    @kept << [k, v]
    "kept #{@kept.size}"
  end
end

table = {}
[table, Shelf.new].each { |x| p x.store("k", 1) }
p table

def put(x, k, v) = x.store(k, v)
p put({}, :a, 2), put(Shelf.new, :a, 2)

# A receiver that is only ever a Hash.
h = {"a" => 1}
p h.store("b", 2), h
sizes = Hash.new(0)
%w[x yy x].each { |w| sizes.store(w, sizes[w] + w.size) }
p sizes
last = h.store("c", 3) + 1
p last
