require_relative "bulk"
a = [:first]
h = {0 => false}
item = ["item"]
p Bulk.append(a, item).equal?(a), a, a[1].equal?(item)
p Bulk.insert(h, item).equal?(h), h, h[2].equal?(item)
p Bulk.empty(a, h).equal?(a), a, h
begin
  Bulk.append(a.freeze, item)
rescue FrozenError => e
  p e.class
end
begin
  p Bulk.empty(a, h)
rescue FrozenError => e
  p e.class
end
