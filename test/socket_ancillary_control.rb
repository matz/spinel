# A control given to #sendmsg by a program that only sends: any object with the methods level, type and data
require "socket"
class Control
  def initialize(io) = @io = io
  def level = Socket::SOL_SOCKET
  def type = Socket::SCM_RIGHTS
  def data = [@io.fileno].pack("i")
end
a, b = UNIXSocket.pair
p a.sendmsg("one", 0, nil, Control.new(a))
p a.sendmsg_nonblock("two!", 0, nil, Control.new(a), Control.new(b))
rest = [0, nil, Control.new(b)]
p a.sendmsg("three", *rest)
begin
  a.sendmsg("four", 0, nil, 5)
rescue NoMethodError => e
  puts e.message
end
p b.recv(100)
