# The result of SSLSocket#write_nonblock is an Integer or, with
# exception: false, :wait_readable or :wait_writable. A guard on it types the
# Integer arm, so a method annotated to take an Integer is passed one without
# the argument being boxed (the infer-test compiles this with --warn-widen).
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

LEAF = OpenSSL::X509::Certificate.new(LEAF_PEM)
KEY = OpenSSL::PKey.read(KEY_PEM)

class Budget
  #: (Float, Integer) -> Float
  def self.credit(waited, bytes)
    remaining = waited - bytes / 1024.0
    remaining > 0.0 ? remaining : 0.0
  end

  def initialize(ssl)
    @ssl = ssl
  end

  def run(data)
    result = @ssl.write_nonblock(data, exception: false)
    if result.is_a?(Integer)
      Budget.credit(4.0, result)
    else
      -1.0
    end
  end
end

server = TCPServer.new("127.0.0.1", 0)
port = server.addr[1]
sctx = OpenSSL::SSL::SSLContext.new
sctx.cert = LEAF
sctx.key = KEY
t = Thread.new do
  sock = server.accept
  ssl = OpenSSL::SSL::SSLSocket.new(sock, sctx)
  ssl.accept
  line = ssl.gets
  ssl.close
  sock.close
  line
end

cctx = OpenSSL::SSL::SSLContext.new
cctx.verify_mode = OpenSSL::SSL::VERIFY_NONE
sock = TCPSocket.new("127.0.0.1", port)
ssl = OpenSSL::SSL::SSLSocket.new(sock, cctx)
ssl.connect
budget = Budget.new(ssl)
p budget.run("ping\n")
ssl.close
sock.close
p t.value
