# A class keeps its class methods where it comes out of a splat (it has no
# to_a, so `[*K]` is [K]), a KeyError's key, a Hash's store, or a nested
# Array flattened. Each route has a class and a runner of its own: one
# shared by them all would take any class, and hide a route that loses it.

class KSplat
  def self.zap = :splat
end
class RunSplat
  def go(r) = r.is_a?(Integer) ? r : r.zap
end
p RunSplat.new.go([*KSplat].first), RunSplat.new.go(3)

class KWrapped
  def self.zap = :wrapped
end
class Wrap
  attr_reader :x
  def initialize(x) = @x = [*x]
end
class RunWrapped
  def go(r) = r.is_a?(Integer) ? r : r.zap
end
p RunWrapped.new.go(Wrap.new(KWrapped).x[0]), RunWrapped.new.go(3)

class KConverted
  def self.zap = :converted
end
class Pair
  def initialize(*x) = @x = x
  def to_a = @x
end
class RunConverted
  def go(r) = r.is_a?(Integer) ? r : r.zap
end
p RunConverted.new.go([1, *Pair.new(2, KConverted)][2]), RunConverted.new.go(3)

class KMember
  def self.zap = :member
end
Two = Struct.new(:a, :b)
class RunMember
  def go(r) = r.is_a?(Integer) ? r : r.zap
end
p RunMember.new.go([*Two.new(1, KMember)][1]), RunMember.new.go(3)

class KPushed
  def self.zap = :pushed
end
def pushed
  a = [1]
  a.push(*KPushed)
  a
end
class RunPushed
  def go(r) = r.is_a?(Integer) ? r : r.zap
end
p RunPushed.new.go(pushed[1]), RunPushed.new.go(3)

class KWritten
  def self.zap = :written
end
def written
  a = *KWritten
  a
end
class RunWritten
  def go(r) = r.is_a?(Integer) ? r : r.zap
end
p RunWritten.new.go(written[0]), RunWritten.new.go(3)

class KStored
  def self.zap = :stored
end
class RunStored
  def go(r) = r.is_a?(Integer) ? r : r.zap
end
p RunStored.new.go({}.store(:k, KStored)), RunStored.new.go(3)

class KMissing
  def self.zap = :missing
end
def missing
  { a: 1 }.fetch(KMissing)
rescue KeyError => e
  e.key
end
class RunMissing
  def go(r) = r.is_a?(Integer) ? r : r.zap
end
p RunMissing.new.go(missing), RunMissing.new.go(3)

class KFlatBang
  def self.zap = :flatbang
end
def flat_bang
  a = [[1, [2, [KFlatBang]]]]
  a.flatten!
  a
end
class RunFlatBang
  def go(r) = r.is_a?(Integer) ? r : r.zap
end
p RunFlatBang.new.go(flat_bang[2]), RunFlatBang.new.go(3)

class KFlat
  def self.zap = :flat
end
class RunFlat
  def go(r) = r.is_a?(Integer) ? r : r.zap
end
p RunFlat.new.go([[1, [2, [KFlat]]]].flatten[2]), RunFlat.new.go(3)

# a to_a an attr_reader makes, a Struct's members into another Struct, and
# a to_ary flatten! asks
class Listed
  attr_reader :to_a
  def initialize(*list) = @to_a = list
end
class ByReader; def self.via_reader = :reader; end
class RunReader; def go(r) = r.is_a?(Integer) ? r : r.via_reader; end
p RunReader.new.go([*Listed.new(1, ByReader)][1]), RunReader.new.go(3)

MemberPair = Struct.new(:a, :b)
MemberTwo = Struct.new(:c, :d)
class ByMembers; def self.via_members = :members; end
class RunMembers; def go(r) = r.is_a?(Integer) ? r : r.via_members; end
p RunMembers.new.go(MemberTwo.new(*MemberPair.new(1, ByMembers)).d), RunMembers.new.go(3)

class Convertible
  def initialize(list) = @list = list
  def to_ary = @list
end
class ByToAry; def self.via_to_ary = :to_ary; end
class RunToAry; def go(r) = r.is_a?(Integer) ? r : r.via_to_ary; end
nested = [2, [Convertible.new([1, ByToAry])]]
nested.flatten!
p RunToAry.new.go(nested[2]), RunToAry.new.go(3)

# a to_ary whose answer nests another Array, which flatten opens too
class NestedConvertible
  def to_ary = [1, [ByNestedToAry]]
end
class ByNestedToAry; def self.via_nested = :nested; end
class RunNested; def go(r) = r.is_a?(Integer) ? r : r.via_nested; end
p RunNested.new.go([NestedConvertible.new].flatten[1]), RunNested.new.go(3)
