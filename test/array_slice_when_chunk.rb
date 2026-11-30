# Array#slice_when and Array#chunk on int_array. Materialises
# directly (no Enumerator); .to_a is a no-op on the result.

puts [1, 2, 3, 4, 5].slice_when { |a, b| b > 3 }.to_a.inspect
puts [1, 2, 2, 3, 3, 3, 4].chunk { |x| x }.to_a.inspect
# Empty array: empty result.
puts [].slice_when { |a, b| true }.to_a.inspect

# Inspect the materialized groups with the same predicate rules as to_a.
ints = [1, 2, 3]
puts ints.slice_when { |a, b| 0 }.to_a.inspect
puts ints.slice_when { |a, b| nil }.to_a.inspect
puts ints.slice_when { |a, b| a == 1 ? nil : 0 }.to_a.inspect

live = [1, 2]
puts live.slice_when { |a, b| live << 3 if b == 2; false }.to_a.inspect

# The existing standalone inspection reaches only the live receiver.
bare = [1, 2, 3]
puts bare.slice_when { |a, b| bare.pop if a == 1; raise "stale slice predicate" if a == 2; false }.inspect.empty?
