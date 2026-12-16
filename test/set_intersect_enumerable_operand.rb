# Set#intersect? and #disjoint? of an operand that is no Set walk it as
# CRuby's do: an Enumerable's members (a Hash's [key, value] pairs) are
# tested against the Set, one with no each raises NoMethodError for each,
# and an object that is not Enumerable (one with an each of its own, an
# Integer, nil) is an ArgumentError. Before, the Set asked the operand
# include? of each member: a Hash answered by its keys and an object with
# no include? answered false.
class SiEa; def each = (yield 3; self); end
class SiEn; include Enumerable; end
class SiEw; include Enumerable; def each = (yield 4; yield 5; self); end
def t
  p yield
rescue => e
  p [e.class, e.message]
end
s = Set[1, 4]
[SiEa.new, SiEn.new, SiEw.new, [3], [4], {1 => 2}, {[1, 2] => 3}, 1..3, 5..9, [4].each, 7, nil, Set[4], Set[9]].each do |o|
  t { s.intersect?(o) }
  t { s.disjoint?(o) }
end
t { Set[[1, 2]].intersect?({1 => 2}) }
t { Set[1].compare_by_identity.intersect?([1]) }
