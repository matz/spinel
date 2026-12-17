# A miss yields one key. Only the block shape decides how to unpack it.
h = {1 => 2}
p h.fetch_values(1, [3, 4], 5, [], [6]) { |a, b| [a, b] }
p h.fetch_values(1, 2, [3, 4], [3, nil]) { |k, v = (puts "default"; 7)| [k, v] }
p h.fetch_values([3, 4], 7) { |x, *y| [x, y] }
p h.fetch_values([3, 4], 7) { |x,| x }
p h.fetch_values(1, [3, 4]) { |*args| args }

class Key
  def to_ary
    [6, 9]
  end
end
p({1 => 2}.fetch_values(Key.new) { |a, b| [a, b] })
