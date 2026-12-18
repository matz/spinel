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

p h.fetch_values(2) { |k| p k; k = []; k << 3 }
seen = 0
p h.fetch_values(2) { |k|
  seen += 1
  if seen == 1
    k += 1
    redo
  end
  next k
}
p h.fetch_values(2**65) { |*keys| keys }
seen = 0
p h.fetch_values(2) { |k| seen += 1; redo if seen == 1; k }

# Redo keeps changes to the destructured names until the next miss.
seen = 0
p h.fetch_values([3, 4], [6, 7]) { |(a, b)|
  seen += 1
  if seen.odd?
    a += 1
    redo
  end
  [a, b]
}
p h.fetch_values([3, 4]) { |a, b| p a, b; a = [7]; b = [9]; [a, b] }
