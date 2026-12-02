# spinel: rbs-seed-run
# An ivar the seed declares Array[untyped] or Hash[untyped, untyped] holds
# elements of any kind: a literal written into it is built with boxed
# elements, not typed by its own (an Array[Float] refused as a
# contradiction, a String-keyed Hash raising on a Symbol key).
class UntypedElemHolder
  def initialize = @list = [1.5]
  def add(x) = @list << x
  def show = p(@list)
end
h = UntypedElemHolder.new
h.add(2)
h.show

class UntypedElemIntList
  def initialize = @list = [1]
  def show = p(@list)
end
UntypedElemIntList.new.show

class UntypedElemCache
  def initialize = @c = {"a" => 1}
  def add(k) = @c[k] ||= 9
  def get = @c
end
c = UntypedElemCache.new
c.add(:z)
p c.get

class UntypedElemBase
  def initialize = @c = {1 => 2}
  def get = @c
end
class UntypedElemSub < UntypedElemBase
  def put = @c["x"] = "y"
end
s = UntypedElemSub.new
s.put
p s.get
