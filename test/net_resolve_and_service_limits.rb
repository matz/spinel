# Hostname and service name copies in network resolution and byte-escape
# formatting in encoding errors handle values at and above buffer limits.
require "socket"

a = Addrinfo.tcp("localhost", 80)
p a.ip_port
p a.ip_address == "127.0.0.1" || a.ip_address == "::1"

begin
  Addrinfo.tcp("a" * 1025, 80)
  puts "unexpected"
rescue SocketError, ArgumentError
  puts "overlong-host-rejected"
end

p Socket.getservbyname("http")

begin
  Socket.getservbyname("x" * 255)
  puts "unexpected"
rescue SocketError
  puts "svc-255-rejected"
end

begin
  Socket.getservbyname("x" * 256)
  puts "unexpected"
rescue SocketError
  puts "svc-256-rejected"
end

begin
  "\x01\x80\xFF".b.encode("UTF-8", "ASCII")
rescue Encoding::InvalidByteSequenceError => e
  puts e.message
end

begin
  "\xAB".b.encode("UTF-8", "ASCII")
rescue Encoding::InvalidByteSequenceError => e
  puts e.message
end
