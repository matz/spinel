# The first lookup sees changes made while evaluating later keys.
h = {1 => [5]}
p h.dig(1, (h[1] = [9]; 0))

# A default block runs after every key has been evaluated.
paths = Hash.new { |_, key| p key; [8] }
paths[1] = [5]
p paths.dig(2, (puts "key"; 0))
p paths.dig(:other, 0)

# A key of a different class misses and still gets the default.
counts = Hash.new(7)
counts[1] = 2
p counts.dig(:other)
p counts.dig(1)

# A key can replace the local without replacing the receiver of this call.
original = {1 => 10}
p original.dig((original = {1 => 20}; 1))
p original[1]
