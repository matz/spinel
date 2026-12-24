# spinel: linux -- macOS takes one control message per call and raises EINVAL for two
# Two controls given to one #sendmsg and one #sendmsg_nonblock
require "socket"
class Control
  def initialize(io) = @io = io
  def level = Socket::SOL_SOCKET
  def type = Socket::SCM_RIGHTS
  def data = [@io.fileno].pack("i")
end
a, b = UNIXSocket.pair
p a.sendmsg("one", 0, nil, Control.new(a), Control.new(b))
p b.recv(10)
p a.sendmsg_nonblock("two!", 0, nil, Control.new(a), Control.new(b))
p b.recv(10)
