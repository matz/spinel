require_relative "arysize"
a = [1, 2, 3, 4]
p ArySize.delete_at(a, 1), ArySize.delete_at(a, -1), ArySize.delete_at(a, 8), a
p ArySize.resize(a, 1).equal?(a), a
p ArySize.resize(a, 5)
p ArySize.delete_at(a, 0)
p ArySize.resize(a, 0), ArySize.resize([1.5], 2)
ice = [1, 2].freeze
[1, 2, 3].each do |size|
  begin
    p ArySize.resize(ice, size)
  rescue FrozenError => e
    p e.class
  end
end
[0, 9].each do |i|
  begin
    p ArySize.delete_at(ice, i)
  rescue FrozenError => e
    p e.class
  end
end
items = [:head, :tail]
ArySize.delete_at(items, 0)
ArySize.resize(items, 129)
p items.size, items.first, items.last
