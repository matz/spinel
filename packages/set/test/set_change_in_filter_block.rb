# A block given to delete_if, reject!, keep_if, select!, map!, classify or
# divide runs inside a walk of the Set, as each's does: what a filter took out
# is gone at once, and stays out when the block raises or breaks; no member
# may join; a member the block deletes is not visited.
require "set"

def report(label, set)
  r = yield
  puts "#{label}: #{r.inspect} #{set.inspect}"
rescue => e
  puts "#{label}: #{e.class}: #{e.message} #{set.inspect}"
end

# down to a size, asked of the Set itself
s = Set[1, 2, 3, 4]
s.delete_if { s.size > 2 }
p s
s = Set["a", "b", "c", "d"]
p s.select! { s.size <= 3 }, s

# left early
s = Set[1, 2, 3]
report("raise in delete_if", s) { s.delete_if { |x| raise "stop" if x == 3; true } }
s = Set[1, 2, 3]
report("raise in keep_if", s) { s.keep_if { |x| raise "stop" if x == 3; false } }
s = Set[1, 2, 3]
report("break from reject!", s) { s.reject! { |x| break :out if x == 2; true } }
s = Set[1, 2, 3]
report("break from select!", s) { s.select! { |x| break :out if x == 2; false } }
s = Set[1, 2, 3]
report("raise in map!", s) { s.map! { |x| raise "stop" if x == 3; x * 2 } }
s << 9
p s

# a member joining
s = Set[1, 2, 3]
report("add in delete_if", s) { s.delete_if { |x| s << 7; true } }
s = Set[1, 2, 3]
report("merge in reject!", s) { s.reject! { |x| s.merge([7]); true } }
s = Set[1, 2, 3]
report("replace in map!", s) { s.map! { |x| s.replace([7]); x } }
s = Set[1, 2, 3]
report("add in classify", s) { s.classify { |x| s << 7; x.odd? } }
s = Set[1, 2, 3]
report("add in divide", s) { s.divide { |x| s << 7; x.odd? } }
s = Set[1, 2, 3]
report("add in map", s) { s.map { |x| s << 7; x } }

# a member leaving
s = Set[1, 2, 3, 4]
seen = []
report("delete in keep_if", s) { s.keep_if { |x| seen << x; s.delete(1); s.delete(3); true } }
p seen
s = Set[1, 2, 3]
report("clear in keep_if", s) { s.keep_if { |x| s.clear; true } }
s = Set[1, 2, 3]
report("freeze in delete_if", s) { s.delete_if { |x| s.freeze; x < 3 } }

# more members than leave one at a time, and an identity Set
s = Set.new(1..1000)
report("large", Set[]) { s.delete_if { |x| raise "stop" if x > 900; x.even? } }
p s.size, s.include?(900), s.include?(902), s.include?(899), s.first(3)
p s.reject! { |x| x > 10_000 }, s.select! { |x| x < 4 }
s << 2
p s, s.include?(899)
s = Set[:a, :b, :c].compare_by_identity
p s.reject! { |x| x == :b }.to_a, s.include?(:b), s.include?(:c)
s = Set.new(1..20)
s.delete_if { |x| x % 3 == 0 }
p s, s.include?(3), s.include?(4), s.add?(4), s.add?(3)
