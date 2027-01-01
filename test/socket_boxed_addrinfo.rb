# An Addrinfo or a Socket whose class is known only at run time: the methods
# that open, bind and connect a socket, and those that take a block or an
# argument in the one and not in the other.
require "socket"

def try(what)
  puts "#{what}: #{yield.inspect}"
rescue StandardError, NoMethodError => e
  puts "#{what}: #{e.class}: #{e.message}"
end

server = TCPServer.new("127.0.0.1", 0)
port = server.addr[1]
address = Addrinfo.tcp("127.0.0.1", port)
any = Addrinfo.tcp("127.0.0.1", 0)

[address, nil].compact.each do |a|
  try("connect") { s = a.connect; [s.class, s.remote_address.ip_port == port, s.close] }
  try("connect, timed") { s = a.connect(timeout: 5); [s.class, s.close] }
  try("connect_from") { s = a.connect_from("127.0.0.1", 0); [s.local_address.ip_address, s.close] }
  try("connect_from, timed") { s = a.connect_from("127.0.0.1", 0, timeout: 5); [s.class, s.close] }
  try("family_addrinfo") { a.family_addrinfo("127.0.0.1", 80).ip_unpack }
  try("family_addrinfo, itself") { a.family_addrinfo.equal?(a) }
  try("getnameinfo") { a.getnameinfo(Socket::NI_NUMERICHOST | Socket::NI_NUMERICSERV) == ["127.0.0.1", port.to_s] }
  try("bind, an argument") { a.bind(1) }
  try("connect, an argument") { a.connect(1) }
end

[any, 1].each do |a|
  try("connect_to") { s = a.connect_to("127.0.0.1", port); [s.remote_address.ip_port == port, s.close] }
  try("bind") { s = a.bind; [s.class, s.local_address.ip_address, s.close] }
  try("listen") { s = a.listen; [s.class, s.local_address.ip_port > 0, s.close] }
  try("listen, a backlog") { s = a.listen(3); [s.class, s.close] }
end

# Socket's own of the names take an address, packed or not, and answer 0
[Socket.new(:INET, :STREAM), 1].each do |s|
  try("Socket#bind") { s.bind(any) }
  try("Socket#listen") { s.listen(3) }
end
[address, address.to_sockaddr].each do |to|
  [Socket.new(:INET, :STREAM), nil].compact.each do |s|
    try("Socket#connect") { [s.connect(to), s.remote_address.ip_port == port] }
  end
end
[Socket.new(:INET, :STREAM), UDPSocket.new, nil].compact.each do |s|
  try("bind, none") { s.bind }
  try("connect, none") { s.connect }
end
try("bind, one") { [UDPSocket.new, nil].first.bind(any) }
[server, nil].compact.each do |s|
  try("listen, none") { s.listen }
  try("TCPServer#listen") { s.listen(5) }
  try("TCPServer#bind") { s.bind(any) }
end
