# A Set keeps each member under the hash it joined with, as CRuby's table
# does: two distinct Sets that each hold themselves are not equal, and a
# member changed afterwards is found again only after reset. Up to eight
# members (a walk) and past eight (an index) answer alike.
require "set"
a = Set.new; a << a
b = Set.new; b << b
p a == b
p a == a
p a.eql?(b), a.hash == b.hash
c = Set[1]; c << c
d = Set[1]; d << d
p c == d
p a.subset?(b), a.superset?(b), a <= b
p a.include?(a), a.include?(b)
h = {a => 1}
p h[b], h[a]
x = [a]; y = [b]
p x == y
e = Set[1, 2]; f = Set[2, 1]
p e == f
n1 = Set[Set[1]]; n2 = Set[Set[1]]
p n1 == n2
p a.disjoint?(b), a.intersect?(b), a <=> b
p [a, b].uniq.size, ([a] - [b]).size
k = [1]
s = Set[k, [2]]
k << 9
p s.include?(k), s.include?([1]), s.include?([1, 9]), s.size
s.delete(k); p s.size
s.reset
p s.include?(k), s.include?([1, 9])
s.delete(k); p s.size
u = Set[[1], [2], [3]]
u.each { |m| m << 0 }
p u.include?([1, 0]), u.to_a
p u.add?([1, 0]).nil?, u.size
p u.reject! { |m| m[0] == 2 }.size, u.include?([3, 0])
p u.dup.include?([3, 0]), u.dup.include?([1, 0])
p (u | Set[[7]]).include?([3, 0])
p Set[1, "a", :b, 2.5, nil].include?("a"), Set[1, 2] == Set[2, 1], Set[1,2].delete(1).to_a
k = [1]
s = Set[k, [2], 20, 21, 22, 23, 24, 25, 26, 27]
k << 9
p s.include?(k), s.include?([1]), s.include?([1, 9]), s.size
s.delete(k); p s.size
s.reset
p s.include?(k), s.include?([1, 9])
s.delete(k); p s.size
u = Set[[1], [2], [3], 10, 11, 12, 13, 14, 15, 16]
u.each { |m| m << 0 }
p u.include?([1, 0]), u.to_a
p u.add?([1, 0]).nil?, u.size
p u.reject! { |m| m[0] == 2 }.size, u.include?([3, 0])
p u.dup.include?([3, 0]), u.dup.include?([1, 0])
p (u | Set[[7]]).include?([3, 0])
