# Methods that Array or Hash define themselves walk the elements, even in a
# subclass with its own each. Only the names that Array or Hash get from
# Enumerable walk the subclass's each.

class TenTimes < Array
  def each
    super { |x| yield x * 10 }
  end
end
l = TenTimes.new([1, 2, 3])
p l.find_index { |x| x == 2 }
p l.find { |x| x > 1 }
p l.detect { |x| x == 3 }
p l.count { |x| x > 1 }
p l.none? { |x| x > 5 }
p l.one? { |x| x == 1 }
p l.minmax
# from Enumerable: these walk the subclass's each
p l.each_slice(2).to_a
p l.filter_map { |x| x }
p l.inject { |a, b| a + b }

class Deeper < TenTimes; end
d = Deeper.new([4, 5])
p d.find { |x| x > 4 }
p d.each_entry.to_a

module EachTwice
  def each
    super { |x| yield x; yield x }
  end
end
class Twice < Array
  include EachTwice
end
t = Twice.new([1, 2])
p t.count { |x| x == 1 }

class OneEntry < Hash
  def each
    yield :z, 9
    self
  end
end
h = OneEntry.new
h[:a] = 1
h[:b] = 2
p h.any? { |k, v| v == 2 }
p h.map { |k, v| v }
p h.select { |k, v| v > 1 }

# a prepended Enumerable answers ahead of Array's and Hash's own methods
module EnumAgain; include Enumerable; end
class PreTen < Array
  prepend Enumerable
  def each; yield 10; end
end
class PreTenSub < PreTen; end
class PreMod < Array
  prepend EnumAgain
  def each; super { |x| yield x * 10 }; end
end
class PreHash < Hash
  prepend Enumerable
  def each; yield [:k, 1]; end
end
p PreTen[1, 2, 3].count, PreTenSub[1, 2, 3].count, PreMod[1, 2, 3].count { |x| x > 5 }
p PreHash[a: 1, b: 2].count, PreHash[a: 1].any? { |k, v| k == :k }

# a nested prepend reaches Enumerable too; take_while, drop_while and cycle walk the elements
module PreInner; prepend Enumerable; end
module PreOuter; prepend PreInner; end
class PreNested < Array
  prepend PreOuter
  def each; super { |x| yield x * 10 }; end
end
p PreNested[1, 2, 3].count { |x| x > 5 }
class SameEach < Array; def each; super; end; end
se = SameEach[1, 2]
cyc = []
p se.take_while { |x| x < 2 }, se.drop_while { |x| x < 2 }, se.cycle(1) { |x| cyc << x }, cyc
# find and detect with a nil fallback take the builtin's method too
p SameEach[1, 2].find(nil) { |x| x == 2 }, SameEach[1, 2].detect(nil) { |x| x == 2 }
class OwnFindNil < Array; def each; super; end; def find(x = :none); [:own, x]; end; end
p OwnFindNil[1].find(nil)
# a mixed-type subclass, an empty one, and a block that changes the array
p SameEach[1, "x"].find_index { |v| v == "x" }, SameEach.new.find_index { |v| v == 1 }
se = SameEach[1, 2]; p se.find { se[0] = 9; true }
class OwnDetect < Array; def each; super; end; def detect(x = :default); x; end; end
p OwnDetect[1].detect(nil)
tc = []; l.cycle(1) { |x| tc << x }
p l.take_while { |x| x < 3 }, l.drop_while { |x| x < 2 }, tc
# minmax with a block goes on to Enumerable's, which walks the subclass's each
p l.minmax { |a, b| b <=> a }
