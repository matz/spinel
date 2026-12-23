# Set#subtract and Set#- remove many members at once, as CRuby 4.0's do:
# the survivors keep their order, duplicates and absent members in the
# operand change nothing, an identity Set matches by equal? only, a member
# changed after it joined stays under the hash it joined with, removing
# during a walk still yields each remaining member once, an operand
# element whose hash raises or rebuilds the Set partway leaves it
# consistent, and a Set in its own operand hashes its live membership.
require "set"

s = Set.new((1..36).to_a)
p s.subtract((1..36).select { |i| i.even? }).to_a
p s.size, s.include?(3), s.include?(4)
p s.subtract([4, 4, 99, 100]).to_a
p s.subtract([]).to_a
p s.subtract(1..3).to_a
p s.subtract(s).to_a

t = Set.new((1..24).to_a)
r = t - (1..16).to_a
p r.to_a, t.size, r.equal?(t)

u = Set[nil, false, 1, 2, 3, 4, 5, 6, 7, 8]
p u.subtract([nil, false, nil]).to_a

v = Set[Float::NAN] + (1..24).to_a
p v.include?(Float::NAN)
v.subtract([Float::NAN] + (1..15).to_a)
p v.to_a, v.include?(Float::NAN)

w = Set.new(("a".."z").to_a)
p w.subtract(("a".."p").to_a + ["z"]).to_a
p w.to_a.all? { |x| x.frozen? }

class K
  attr_accessor :n
  def initialize(n)
    @n = n
  end
  def hash
    @n.hash
  end
  def eql?(o)
    o.is_a?(K) && o.n == @n
  end
  def inspect
    "K#{@n}"
  end
end

a = K.new(1)
b = K.new(1)
id = Set.new.compare_by_identity
id << a << b
(10..30).each { |i| id << i }
id.subtract([K.new(1), 11, 13, 15, 17, 19, 21, 23, 25, 27, 29, 10, 12, 14, 16, 18])
p id.size, id.include?(a), id.include?(b)
id.subtract([a])
p id.size, id.include?(a), id.include?(b)
p (id - [b]).size, id.include?(b)

m = K.new(1)
mut = Set[m, 10, 11, 12, 13, 14, 15, 16, 17]
m.n = 2
mut.subtract([K.new(1), K.new(2), 11, 12])
p mut.size, mut.include?(m)
mut.reset
p mut.include?(m), mut.size

walk = Set[1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12]
seen = []
walk.each { |x| seen << x; walk.subtract([2, 3]) if x == 1 }
p seen
p walk.to_a

small = Set[1, 2, 3]
p small.subtract([2]).to_a
p (Set[1, 2, 3] - [1, 2, 3]).to_a

f = Set[1, 2, 3, 4, 5, 6, 7, 8, 9, 10].freeze
begin
  f.subtract([1])
rescue FrozenError
  p :frozen
end
p (f - [1, 2]).to_a

# An operand element whose hash raises partway leaves the members met
# before it removed and the Set consistent, as CRuby's does. Each
# operand element is hashed once, hit or miss.
class Flaky
  attr_reader :n
  def initialize(n, calls)
    @n = n
    @calls = calls
  end
  def hash
    @calls << @n
    raise "hash boom" if @n > 50
    @n.hash
  end
  def eql?(o)
    o.is_a?(Flaky) && o.n == @n
  end
  def inspect
    "F#{@n}"
  end
end

calls = []
part = Set.new((1..24).map { |i| Flaky.new(i, calls) })
begin
  part.subtract((1..16).map { |i| Flaky.new(i, calls) } + [Flaky.new(99, calls)])
rescue RuntimeError
  p :raised
end
p part.to_a.map { |e| e.n }
p part.to_a.all? { |e| part.include?(e) }

whole = Set.new((1..24).map { |i| Flaky.new(i, calls) })
begin
  whole.subtract([Flaky.new(99, calls)] + (1..16).map { |i| Flaky.new(i, calls) })
rescue RuntimeError
  p :raised
end
p whole.to_a.map { |e| e.n }

counted = Set.new((1..24).map { |i| Flaky.new(i, calls) })
calls.clear
counted.subtract((1..16).map { |i| Flaky.new(i, calls) } + [Flaky.new(41, calls), Flaky.new(42, calls)])
p calls.size, counted.size
p counted.to_a.all? { |e| counted.include?(e) }

tiny = Set.new.compare_by_identity
tiny << a << b
tiny.subtract([a, b])
p tiny.size

# A member an operand element's hash adds back on the way stays a
# member, in the place its re-addition put it.
class Plain
  attr_reader :n
  def initialize(n)
    @n = n
  end
  def hash
    @n.hash
  end
  def eql?(o)
    o.is_a?(Plain) && o.n == @n
  end
  def inspect
    "P#{@n}"
  end
end

class Adder
  attr_reader :n
  def initialize(n, set, z)
    @n = n
    @set = set
    @z = z
  end
  def hash
    @set.add(@z)
    @n.hash
  end
  def eql?(o)
    o.is_a?(Adder) && o.n == @n
  end
  def inspect
    "A#{@n}"
  end
end

mut2 = Set.new((1..24).map { |i| Plain.new(i) })
z = Plain.new(99)
mut2.add(Adder.new(1, mut2, z))
mut2.delete(Adder.new(1, mut2, z))
mut2.subtract([z, Adder.new(77, mut2, z)] + (1..14).map { |i| Plain.new(i) })
p mut2.to_a.map { |e| e.n }
p mut2.include?(z), mut2.to_a.all? { |e| mut2.include?(e) }

# An operand element whose hash clears, replaces, resets or
# re-identifies the Set partway leaves it consistent, as CRuby's does.
class Hook
  attr_reader :n
  def initialize(n, &blk)
    @n = n
    @blk = blk
  end
  def hash
    @blk.call if @blk
    @n.hash
  end
  def eql?(o)
    o.is_a?(Hook) && o.n == @n
  end
  def inspect
    "H#{@n}"
  end
end

def hooks(range)
  range.map { |i| Hook.new(i) }
end

cleared = Set.new(hooks(1..24))
cleared.subtract([Hook.new(1), Hook.new(2) { cleared.clear }] + hooks(3..16))
p cleared.to_a.map { |e| e.n }, cleared.size, cleared.empty?, cleared.include?(Hook.new(9))

replaced = Set.new(hooks(1..24))
replaced.subtract([Hook.new(1), Hook.new(2) { replaced.replace(hooks(100..101)) }] + hooks(3..16))
p replaced.to_a.map { |e| e.n }, replaced.size, replaced.include?(Hook.new(100))
p replaced.to_a.all? { |e| replaced.include?(e) }

reset_set = Set.new(hooks(1..24))
reset_set.subtract([Hook.new(1), Hook.new(2) { reset_set.reset }] + hooks(3..16))
p reset_set.to_a.map { |e| e.n }, reset_set.include?(Hook.new(1))
p reset_set.to_a.all? { |e| reset_set.include?(e) }

reidentified = Set.new(hooks(1..24))
reidentified.subtract([Hook.new(1), Hook.new(2) { reidentified.compare_by_identity }] + hooks(3..16))
p reidentified.compare_by_identity?, reidentified.size
p reidentified.to_a.all? { |e| reidentified.include?(e) }

# A Set in its own operand hashes its live membership.
selfref = Set.new((1..20).to_a)
selfref.add(selfref)
selfref.subtract([1, 2, 3, selfref, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15])
p selfref.size, selfref.include?(selfref)
p selfref.to_a.map { |x| x.equal?(selfref) ? :SELF : x }

# Freezing inside hash: that deletion completes, the next raises, and
# the frozen Set stays consistent.
frozen_mid = Set.new(hooks(1..20))
begin
  frozen_mid.subtract([Hook.new(1), Hook.new(2) { frozen_mid.freeze }] + hooks(3..16))
rescue FrozenError
  p :frozen
end
p [frozen_mid.size, frozen_mid.to_a.all? { |e| frozen_mid.include?(e) },
   frozen_mid.include?(Hook.new(1)), frozen_mid.include?(Hook.new(5)), frozen_mid.include?(Hook.new(17))]

# A member removed earlier in the same subtract and then added back by
# a clear or replace inside hash stays a member.
a1 = Hook.new(1)
clear_add = Set.new([a1] + hooks(2..24))
clear_add.subtract([Hook.new(1), Hook.new(2) { clear_add.clear; clear_add.add(a1) }] + hooks(3..16))
p clear_add.to_a.map { |e| e.n }

a2 = Hook.new(1)
replace_add = Set.new([a2] + hooks(2..24))
replace_add.subtract([Hook.new(1), Hook.new(2) { replace_add.replace([a2, Hook.new(100)]) }] + hooks(3..16))
p replace_add.to_a.map { |e| e.n }

# Replacing with another Set copies it without rehashing: members that
# became eql? after joining both stay.
class Mutable
  attr_accessor :n
  def initialize(n)
    @n = n
  end
  def hash
    @n.hash
  end
  def eql?(o)
    o.is_a?(Mutable) && o.n == @n
  end
  def inspect
    "M#{@n}"
  end
end

m1 = Mutable.new(101)
m2 = Mutable.new(102)
other = Set.new([m1, m2] + (103..115).map { |i| Mutable.new(i) })
m2.n = m1.n
replaced_mut = Set.new(hooks(1..24))
replaced_mut.subtract([Hook.new(1), Hook.new(2) { replaced_mut.replace(other) }] + hooks(3..16))
p [replaced_mut.size, replaced_mut.to_a.map { |e| e.n }]

arr_clear_set = Set.new([nil] + (1..20).to_a)
arr_clear = nil
arr_clear = [Hook.new(99) { arr_clear.clear }] + (100..114).to_a
arr_clear_set.subtract(arr_clear)
p [arr_clear_set.include?(nil), arr_clear_set.size]

arr_push_set = Set.new((1..20).to_a)
arr_push = nil
arr_push = [Hook.new(99) { arr_push.push(5) }] + (100..114).to_a
arr_push_set.subtract(arr_push)
p [arr_push_set.include?(5), arr_push_set.size]

class OverrideProbe
  def initialize(set)
    @set = set
  end
  def instance_of?(_klass)
    @set.clear
    false
  end
  def nil?
    @set.clear
    false
  end
  def equal?(other)
    @set.clear unless other.equal?(self)
    super
  end
  def hash
    999
  end
  def eql?(o)
    o.equal?(self)
  end
end

probe_set = Set.new((1..20).to_a)
probe_set.subtract([1, OverrideProbe.new(probe_set)] + (100..113).to_a)
p [probe_set.size, probe_set.include?(1), probe_set.include?(2), probe_set.to_a.all? { |e| probe_set.include?(e) }]

class SubStrProbe < String
  def initialize(s, set, log)
    super(s)
    @set = set
    @log = log
  end
  def instance_of?(_klass)
    @log << :instance_of
    @set.clear
    true
  end
  def hash
    @log << @set.size
    super
  end
end

sub_log = []
sub_set = Set.new(("a".."z").to_a)
sub_probe = SubStrProbe.new("c", sub_set, sub_log)
sub_set.subtract(["a", "b", sub_probe, "d", "e", "f", "g", "h", "i", "j", "k", "l", "m", "n", "o", "p"])
p [sub_log, sub_set.size, sub_set.include?("c"), sub_set.to_a.all? { |e| sub_set.include?(e) }]
