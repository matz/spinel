# A write into the container a reader answers, the reader called through
# the Method it makes (`obj.method(:items).call << x`), takes the ivar's
# slot as the write through the reader itself does.
class Pod
  def initialize(v) = @v = v
  def v = @v
end
class Port
  attr_reader :members, :ip_port, :pair, :h
  def initialize
    @members = []
    @ip_port = ["ok"]
    @pair = ["a", "b"]
    @h = {k: "s"}
  end
  def fill
    Pod.new(members).v[0] = self
    obj = members[0]
    obj.method(:ip_port).call << 42
    obj.method(:pair).call[0] = 7
    obj.method(:h).call[:k] = 1.5
  end
end
port = Port.new
port.fill
p port.ip_port, port.pair, port.h
q = Port.new
q.method(:ip_port).call << :sym
q.method(:pair).call[1] = nil
q.method(:h).call[:z] = [1]
m = q.method(:ip_port)
m.call.push(3)
p q.ip_port, q.pair, q.h

class Box
  attr_reader :members, :list
  def initialize
    @members = []
    @list = ["x"]
  end
  def fill
    Pod.new(members).v[0] = self
    obj = members[0]
    held = obj.method(:list).call
    held << 1
  end
end
b = Box.new
b.fill
p b.list
