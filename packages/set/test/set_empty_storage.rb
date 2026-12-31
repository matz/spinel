require "set"

a = Set.new
b = Set.new
items = a.to_a
items << :copy
p a.size, b.size
a << 1 << 1 << 2
p a.to_a, b.to_a
p b.delete(1).empty?, b.dup.add(4).to_a, b.empty?
p a.clear.add(3).to_a
12.times { |i| b.add(i) }
12.times { |i| b.delete(i) }
p b.empty?, b.add(8).to_a, b.include?(8)
c = Set.new.compare_by_identity
p c.delete(2).empty?, c.add(1).to_a, c.clear.add(2).to_a
