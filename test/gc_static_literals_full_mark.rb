# Frozen literals reached from live objects stay whole across full
# collections, keep their identity, and still work as identity Hash keys.
def lits
  ["alpha", "beta", "gamma delta epsilon"]
end

a = lits
ids = a.map(&:object_id)
h = {}.compare_by_identity
a.each_with_index { |s, i| h[s] = i }
3.times { GC.start }
junk = []
20000.times { |i| junk << "x#{i}" }
junk = nil
GC.start
GC.start
puts a.join(",")
puts a.map(&:object_id) == ids
puts a.all?(&:frozen?)
puts lits.each_with_index.all? { |s, i| h[s] == i }
puts lits[0].equal?(a[0])
