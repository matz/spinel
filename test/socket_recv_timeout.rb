require "socket"

def timed
  yield
rescue IO::TimeoutError => e
  p e.message
end

server = TCPServer.new("127.0.0.1", 0)
client = TCPSocket.new("127.0.0.1", server.addr[1])
peer = server.accept
peer.timeout = 0.05
timed { peer.recv(2) }
timed { peer.recv(16384) }
timed { peer.recv(2, Socket::MSG_PEEK) }
client.write "hi"
p peer.recv(0)
p peer.recv(5)
client.close
peer.close
server.close

socket = UDPSocket.new
socket.bind("127.0.0.1", 0)
socket.timeout = 0.05
timed { socket.recvfrom(2) }
sender = UDPSocket.new
sender.send("ok", 0, "127.0.0.1", socket.addr[1])
p socket.recvfrom(2).first
sender.close
socket.close
