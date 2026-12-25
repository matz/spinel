# A block that a public_send with a computed name passes to a method of
# the program also reaches the Array methods of the same names.
class Page
  def at(n, a) = public_send(n, *a) { |x| [x, 1] == [4, 1] }
  def count_up(n, a) = public_send(n, *a) { |x| p [x, 1] }
end

class Home < Page
  def index(t) = block_given? ? yield(t) : "i#{t}"
  def rindex(t) = yield(t)
  def each(t) = yield(t)
  def delete_if(t) = yield(t)
  def reject(t) = yield(t)
end

h = Home.new
p h.at("index", [4]), h.at("rindex", [5])
p h.at("delete_if", [4]), h.at("reject", [5])
h.count_up("each", [nil])
h.count_up("each", [7])

# a splat call on a boxed receiver may run the builtin's block form
class Finder
  def index(t) = yield(t)
end
class Asker
  def direct(o, a) = o.index(*a) { |x| x == 4.5 }
  def sent(o, n, a) = o.public_send(n, *a) { |x| x == 4.5 }
end
[[Finder.new, [4]], [[4.5, 5.5], []], [["a", nil], []]].each do |o, a|
  p Asker.new.direct(o, a), Asker.new.sent(o, "index", a)
end
