# A script stores a pair in a Hash that the kernel (test/kernel/app.rb)
# made. Each Hash has one kind of key and one kind of value, and the
# kernel reads the new pair.

t = FxKernel.tables
t.names["b"] = "y"
t.counts["b"] = 2
t.squares[3] = 9
t.labels[2] = "two"
puts t.show

# store, a key that the Hash has, and the answer of the store
p t.names.store("c", "z"), (t.counts["a"] = 5)
p t.names, t.counts, t.squares, t.labels
puts t.show

# a frozen Hash
f = FxKernel.tables.names.freeze
begin
  f["b"] = "y"
rescue FrozenError => e
  p e.class
end

# many stores: each one takes the time of one pair
big = FxKernel.tables.squares
20_000.times { |i| big[i + 5] = i }
p big.size, big[20_004]

# A pair of another kind raises in the script, or the Hash takes it: the
# process goes on in each case.
begin
  t.counts["c"] = "three"
rescue TypeError
  nil
end
puts "end"
