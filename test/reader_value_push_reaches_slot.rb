# A push onto a local a reader answered reaches the reader's slot, whatever
# builtin has the reader's name (Hash#dig, Thread.list): the local is the
# slot's own Array, never a converted copy, also when the pushed value is
# of a kind the slot's elements are not
class Pod
  def initialize(v) = @v = v
  def v = @v
end
class Hub
  attr_reader :members, :dig, :list
  def initialize
    @members = []
    @dig = ["d"]
    @list = ["l"]
  end
  def fill
    Pod.new(members).v[0] = self
    obj = members[0]
    h = obj.dig; h << 1
    g = obj.list; g << 2
  end
end
hub = Hub.new
hub.fill
p hub.dig, hub.list
class K
  attr_reader :a
  def initialize = @a = ["x"]
end
k = K.new
h = k.a
h << 1
p k.a
s = "a,b".split(",")
s << 2
p s
