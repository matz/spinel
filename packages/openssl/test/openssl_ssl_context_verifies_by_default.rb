# spinel: not-cruby -- a deliberate difference (docs/limitations.md): a fresh SSLContext reads VERIFY_PEER and
# verify_hostname true and a client verifies with it, where CRuby's reads VERIFY_NONE and false and accepts any
# certificate
require "openssl"
require "socket"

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

c = OpenSSL::SSL::SSLContext.new
p c.verify_mode == OpenSSL::SSL::VERIFY_PEER, c.verify_hostname

server_context = OpenSSL::SSL::SSLContext.new
server_context.add_certificate(OpenSSL::X509::Certificate.new(LEAF_PEM), OpenSSL::PKey.read(KEY_PEM))
tcp = TCPServer.new("127.0.0.1", 0)
PORT = tcp.addr[1]
server = OpenSSL::SSL::SSLServer.new(tcp, server_context)

# (a server asks no client for a certificate unless verify_mode was set)
def dial(server, context)
  accepting = Thread.new do
    ssl = server.accept
    ssl.write("hi")
    ssl.close
  rescue OpenSSL::SSL::SSLError, SystemCallError, IOError
    nil
  end
  socket = TCPSocket.new("127.0.0.1", PORT)
  ssl = context ? OpenSSL::SSL::SSLSocket.new(socket, context) : OpenSSL::SSL::SSLSocket.new(socket)
  begin
    ssl.connect
    answer = ssl.read(2)
  rescue OpenSSL::SSL::SSLError => e
    answer = e.class
  end
  ssl.close
  socket.close unless socket.closed?
  accepting.join
  answer
end

# an unknown authority's certificate is refused with a fresh context and with none given
p dial(server, OpenSSL::SSL::SSLContext.new)
p dial(server, nil)

# and accepted only where the program says so
open_context = OpenSSL::SSL::SSLContext.new
open_context.verify_mode = OpenSSL::SSL::VERIFY_NONE
p dial(server, open_context)
