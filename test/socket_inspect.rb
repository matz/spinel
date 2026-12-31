# spinel: ipv6
# A socket's #inspect: its own class, and for a TCP or UDP one the family,
# address and port of its own end; a UNIXServer has the path it was given,
# and a closed socket says so.
require "socket"
require "tmpdir"

def show(label, socket, port = nil)
  text = socket.inspect.sub(/fd \d+/, "fd N")
  text = text.sub(/, #{port}>/, ", PORT>") if port
  puts "#{label}: #{text}"
end

server = TCPServer.new("127.0.0.1", 0)
client = TCPSocket.new("127.0.0.1", server.addr[1])
accepted = server.accept
show("server", server, server.addr[1])
show("client", client, client.addr[1])
show("accepted", accepted, server.addr[1])
p client.inspect == "#<TCPSocket:fd #{client.fileno}, AF_INET, 127.0.0.1, #{client.addr[1]}>"

udp = UDPSocket.new
show("unbound", udp)
udp.bind("127.0.0.1", 0)
show("bound", udp, udp.addr[1])
six = UDPSocket.new(Socket::AF_INET6)
show("IPv6", six)

plain = Socket.new(:INET, :STREAM)
plain.bind(Addrinfo.tcp("127.0.0.1", 0))
show("Socket", plain)

left, right = UNIXSocket.pair
show("pair", left)

# among other values
[left, [plain], { "a" => udp }].each { |v| puts v.inspect.gsub(/fd \d+/, "fd N").sub(udp.addr[1].to_s, "PORT") }
p "#{accepted}".start_with?("#<TCPSocket:0x")

Dir.mktmpdir do |dir|
  Dir.chdir(dir) do
    unix = UNIXServer.new("a.sock")
    peer = UNIXSocket.new("a.sock")
    side = unix.accept
    show("UNIXServer", unix)
    show("UNIXSocket", peer)
    show("its other end", side)
    p unix.path
    [unix, peer, side].each(&:close)
    show("closed UNIXServer", unix)
    show("closed UNIXSocket", peer)
    begin
      unix.path
    rescue IOError => e
      p e.class
    end
  end
end

[server, client, accepted, udp, six, plain, left, right].each do |socket|
  socket.close
  p socket
end

read, write = IO.pipe
show("a pipe", read)
read.close
p read
write.close
p $stdout
