class Holder
  attr_accessor :items
end

h = Holder.new
h.items = [1, "a", 3].freeze
begin
  h.items[0] += 1
rescue FrozenError => e
  p e.class
end
h.items = +"abc"
h.items[0] += "x"
p h.items
h.items = [1, "a", 3]
h.items[-1] += 1
p h.items
p h.items.frozen?
