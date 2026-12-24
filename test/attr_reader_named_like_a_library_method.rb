# A reader whose name is a method of a library the program does not load
# (Socket::Option#data, Addrinfo#ip_port) is no builtin's on a value that may hold a builtin:
# the local the reader answers is the ivar's own Array, and a push onto it
# reaches the ivar
class Pod
  def initialize(v) = @v = v
  def v = @v
end
class Hub
  attr_reader :members, :data
  def initialize
    @members = []
    @data = ["ok"]
  end
  def fill
    Pod.new(members).v[0] = self
    obj = members[0]; h = obj.data; h << 42
  end
end
hub = Hub.new
hub.fill
p hub.data
class Port
  attr_reader :members, :ip_port
  def initialize
    @members = []
    @ip_port = ["ok"]
  end
  def fill
    Pod.new(members).v[0] = self
    obj = members[0]; h = obj.ip_port; h << 42
  end
end
port = Port.new
port.fill
p port.ip_port
