# a def of Object does not hide a socket class's own class method, nor IO's
require "socket"

def pair = 1
class Object
  def socketpair = 2
end
module Kernel
  def getaddress(_) = 3
end
module Sysopen
  def sysopen(_) = "mine"
end
Object.include Sysopen

a, b = UNIXSocket.pair
b.write("x")
b.close
p a.read

c, d = UNIXSocket.socketpair
d.write("y")
d.close
p c.read

e, f = Socket.pair(:UNIX, :STREAM)
f.close
p e.read

g, h = UNIXSocket.public_send(:pair)
h.close
p g.read

p IPSocket.getaddress("127.0.0.1")
p TCPSocket.getaddress("127.0.0.1")
p UNIXSocket.sysopen(__FILE__).class

p pair, socketpair, getaddress(0), sysopen(0)

# a class with no such class method still raises for the private def
begin
  TCPSocket.pair
rescue NoMethodError => err
  puts err.message
end
