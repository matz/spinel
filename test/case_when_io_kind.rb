# `when` and `in` with a class below IO (a socket class, File) test the
# handle's kind at run time, as is_a? does, instead of folding to false.
require "socket"

def label(x)
  case x
  when TCPServer then "server"
  when TCPSocket then "tcp"
  when UDPSocket then "udp"
  when BasicSocket then "basic"
  when File then "file"
  when IO then "io"
  else "other"
  end
end

def pat(x)
  case x
  in UDPSocket then "udp"
  in IPSocket then "ip"
  in File then "file"
  in IO then "io"
  end
end

udp = UDPSocket.new
server = TCPServer.new("127.0.0.1", 0)
client = TCPSocket.new("127.0.0.1", server.addr[1])
file = File.open(__FILE__)
p [udp.is_a?(UDPSocket), label(udp)]
p [label(server), label(client), label(file), label($stdout)]
p [pat(udp), pat(client), pat(file), pat($stdout)]
p(case udp when IPSocket then 1 else 2 end)
[udp, client, server, file].each(&:close)
