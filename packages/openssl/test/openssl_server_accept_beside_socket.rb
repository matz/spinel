# An accept site whose receiver is an SSLServer or a Socket server, in a
# program that makes a Socket: each answers as CRuby does (the SSLSocket,
# and [Socket, Addrinfo]).
require "openssl"
require "socket"

# the test certificate and key openssl_server_accept.rb uses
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
ctx.cert = OpenSSL::X509::Certificate.new(LEAF_PEM)
ctx.key = OpenSSL::PKey.read(KEY_PEM)

# one accept site whose receiver is an SSLServer or a Socket server: the
# SSLServer answers the SSLSocket, the Socket [Socket, Addrinfo]
def take(server)
  server.accept
end

tcp = TCPServer.new("127.0.0.1", 0)
ssl_server = OpenSSL::SSL::SSLServer.new(tcp, ctx)
t = Thread.new do
  conn = take(ssl_server)
  line = conn.gets
  conn.write("tls: #{line}")
  conn.close
  conn.class
end
client_ctx = OpenSSL::SSL::SSLContext.new
client_ctx.verify_mode = OpenSSL::SSL::VERIFY_NONE
c = OpenSSL::SSL::SSLSocket.new(TCPSocket.new("127.0.0.1", tcp.addr[1]), client_ctx)
c.sync_close = true
c.connect
c.write("one\n")
p c.read
c.close
p t.value

srv = Socket.new(:INET, :STREAM)
srv.bind(Socket.sockaddr_in(0, "127.0.0.1"))
srv.listen(1)
plain = Socket.new(:INET, :STREAM)
plain.connect(srv.local_address.to_sockaddr)
r = take(srv)
p [r.class, r[0].class, r[1].class]
plain.write("two")
p r[0].read(3)
