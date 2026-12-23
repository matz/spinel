# A Range of Hashes or Arrays compares its ends and members by the class's
# own <=> where the program reopens it with one. A <=> that answers nil
# refused nothing: Range.new(h, h) and {a: 1}..{a: 1} built, where CRuby
# raises "bad value for range".
def t; yield; rescue Exception => e; "#{e.class}: #{e.message}"; end
# Before the reopening's <=> is defined, the builtin comparison decides.
early_a = [[1], 1].first
early_h = [{a: 1}, 1].first
p t { Range.new(early_a, [2]) }, t { Range.new(early_h, early_h) }
p t { Range.new(early_a, early_h) }
class Hash; def <=>(o) = nil; end
h = [{a: 1}, 1].first
p t { Range.new(h, h) }, t { {a: 1}..{a: 1} }
class Array
  def <=>(o) = o.is_a?(Array) && size != 1 && o.size != 1 ? size <=> o.size : nil
end
a = [[1], 1].first
p t { Range.new(a, a) }, t { [1]..[2] }
# A <=> that answers a number orders the ends, and cover? asks it too.
r = Range.new([[9, 9], 1].first, [[1, 2, 3], 1].first)
p r, r.cover?([5, 5]), r.cover?([1, 2, 3, 4]), (r === [7, 7, 7])
p [[3, 3, 3], [2, 2], [4, 4, 4, 4]].sort, [[3, 3, 3], [2, 2]].max
# A subclass's own <=> still decides for its instances.
class Array; def <=>(o) = 0; end
class RefusingArray < Array; def <=>(o) = nil; end
class RefusingHash < Hash; def <=>(o) = nil; end
class Hash; def <=>(o) = 0; end
ra = [RefusingArray.new, 1].first
rh = [RefusingHash.new, 1].first
p t { Range.new(ra, ra) }, t { Range.new(rh, rh) }
