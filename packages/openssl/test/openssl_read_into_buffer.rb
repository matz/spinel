# SSLSocket#readpartial and #read_nonblock with a buffer: the bytes replace
# the buffer's contents and the buffer itself is the answer; a read that gets
# no bytes (nothing there yet, or the end of the stream) leaves it as it was.
# At the end CRuby's readpartial raises EOFError and Spinel's answers nil, so
# the test reads both as nil. The certificate is net_smtp_tls's.
require "socket"
require "openssl"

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

context = OpenSSL::SSL::SSLContext.new
context.add_certificate(OpenSSL::X509::Certificate.new(LEAF_PEM), OpenSSL::PKey.read(KEY_PEM))
server = TCPServer.new("127.0.0.1", 0)
go = Queue.new
peer = Thread.new do
  s = OpenSSL::SSL::SSLSocket.new(server.accept, context)
  s.accept
  go.pop
  s.write("one\ntwo three")
  s.close
end

client = OpenSSL::SSL::SSLContext.new
client.verify_mode = OpenSSL::SSL::VERIFY_NONE
c = OpenSSL::SSL::SSLSocket.new(TCPSocket.new("127.0.0.1", server.addr[1]), client)
c.connect

buf = +"old"
p c.read_nonblock(16, buf, exception: false), buf
go << true

# From the socket, then (after gets has read ahead) from what is buffered.
got = c.readpartial(2, buf)
p got, got.equal?(buf)
p c.gets
got = c.readpartial(3, buf)
p got, got.equal?(buf)
got = c.read_nonblock(16, buf)
p got, got.equal?(buf)
peer.join

at_end = begin
  c.readpartial(16, buf)
rescue EOFError
  nil
end
p at_end, buf
p c.read_nonblock(16, buf, exception: false), buf
c.close
server.close
