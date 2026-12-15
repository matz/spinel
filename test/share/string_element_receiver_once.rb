class Box
  def initialize
    @values = [+"ab"]
    @reads = 0
  end
  def values
    @reads += 1
    @values
  end
  def check
    p @reads, @values
  end
end
box = Box.new
box.values[0] << "!" << "?"
box.check
a = [+"a", +"b", +"c"]
t = a.last
a.pop << "!" << "?"
p a, t
v = +"v"
h = {"key" => v}
h.delete("key") << "!" << "?"
p h, v

# A boxed safe conversion tests and returns the same element.
p [box.values[0]&.to_s]
box.check
last = +"last"
items = [+"first", last]
result = 1
result = items.pop&.to_s
p result, items, result.equal?(last)
by_name = {"key" => last}
p [by_name.delete("key")&.to_s, by_name]
