# A client handshake that fails, or that the program gives up on, is closed
# with sysclose. A would-block read on another SSLSocket in the same thread
# still answers :wait_readable afterwards, as it does after a server handshake
# that was given up on.
require "openssl"
require "socket"

# The certificate for turn.jayang-dong.example and its key: the ones
# openssl_server_accept.rb uses.
LEAF_PEM = <<~PEM
-----BEGIN CERTIFICATE-----
MIIBdDCCARmgAwIBAgICFOUwCgYIKoZIzj0EAwIwHDEaMBgGA1UEAwwRSGFuIFJp
dmVyIFRlc3QgQ0EwIBcNMjYxMDE3MTMxNTUzWhgPMjEyNjA5MjMxMzE1NTNaMCMx
ITAfBgNVBAMMGHR1cm4uamF5YW5nLWRvbmcuZXhhbXBsZTBZMBMGByqGSM49AgEG
CCqGSM49AwEHA0IABLd+fb/6Dh7v0j8wTq9i9pMngYdBanyRG+Gx0hNVWGPdXG6v
lmzEDNShpSzBykTn2fdUaBUldnyOAWzdNprHF2CjQjBAMB0GA1UdDgQWBBRSzkcf
82FjWxf5FScoX08DsF8reTAfBgNVHSMEGDAWgBSjujTEcYqXXjx+n6wC/MwOL5VK
0TAKBggqhkjOPQQDAgNJADBGAiEA9iM/A6HVmXKQL7XDGgjN7f2wiWkZ6calAR65
i16rYbcCIQDjR0XO8BgjrG6mI7C5NevMDdYCuW4qRPD35tzRvssOYw==
-----END CERTIFICATE-----
PEM
KEY_PEM = <<~PEM
-----BEGIN EC PRIVATE KEY-----
MHcCAQEEIPIRlQfBz7+HavOzW8H69dntBcUZ0MicF3/FxGctM0W1oAoGCCqGSM49
AwEHoUQDQgAEt359v/oOHu/SPzBOr2L2kyeBh0FqfJEb4bHSE1VYY91cbq+WbMQM
1KGlLMHKROfZ91RoFSV2fI4BbN02mscXYA==
-----END EC PRIVATE KEY-----
PEM

ctx = OpenSSL::SSL::SSLContext.new
ctx.add_certificate(OpenSSL::X509::Certificate.new(LEAF_PEM), OpenSSL::PKey.read(KEY_PEM))

# The first connection gets one byte over TLS and stays open. The second one
# gets a handshake, which its client rejects. The third one gets no reply.
server = TCPServer.new("127.0.0.1", 0)
port = server.addr[1]
done = Queue.new
t = Thread.new do
  first = OpenSSL::SSL::SSLSocket.new(server.accept, ctx)
  first.accept
  first.write("x")
  second = OpenSSL::SSL::SSLSocket.new(server.accept, ctx)
  begin
    second.accept
  rescue OpenSSL::SSL::SSLError
  end
  third = server.accept
  done.pop
  third.close
  "served"
end

trusting = OpenSSL::SSL::SSLContext.new
trusting.verify_mode = OpenSSL::SSL::VERIFY_NONE
a = OpenSSL::SSL::SSLSocket.new(TCPSocket.new("127.0.0.1", port), trusting)
a.connect
p a.read(1)

# The leaf is not in the default store, so verification fails.
strict = OpenSSL::SSL::SSLContext.new
strict.set_params
b = OpenSSL::SSL::SSLSocket.new(TCPSocket.new("127.0.0.1", port), strict)
b.hostname = "turn.jayang-dong.example"
begin
  b.connect_nonblock
rescue IO::WaitReadable
  IO.select([b.to_io])
  retry
rescue IO::WaitWritable
  IO.select(nil, [b.to_io])
  retry
rescue OpenSSL::SSL::SSLError
  puts "rejected"
  b.sysclose
end
p a.read_nonblock(1, exception: false)

# A handshake the peer never answers, closed while it waits.
c = OpenSSL::SSL::SSLSocket.new(TCPSocket.new("127.0.0.1", port), trusting)
p c.connect_nonblock(exception: false)
c.sysclose
p a.read_nonblock(1, exception: false)

# A server handshake the peer never starts, closed while it waits.
srv = TCPServer.new("127.0.0.1", 0)
silent = TCPSocket.new("127.0.0.1", srv.addr[1])
d = OpenSSL::SSL::SSLSocket.new(srv.accept, ctx)
p d.accept_nonblock(exception: false)
d.sysclose
p a.read_nonblock(1, exception: false)

done << true
p t.value
