# Net::HTTP with no verify_mode set verifies the server certificate and its host name, as CRuby's does through
# set_params; with VERIFY_NONE the same server answers.
require "net/https"
require "socket"

CA_PEM = <<~PEM
-----BEGIN CERTIFICATE-----
MIIBjzCCATWgAwIBAgIUI9ic9bX/0AmUyUWTCXiglCPfR0UwCgYIKoZIzj0EAwIw
HDEaMBgGA1UEAwwRSGFuIFJpdmVyIFRlc3QgQ0EwIBcNMjYxMDE3MTMxNTUzWhgP
MjEyNjA5MjMxMzE1NTNaMBwxGjAYBgNVBAMMEUhhbiBSaXZlciBUZXN0IENBMFkw
EwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAEE4L0e4gJjpuc16X4tfwznrmlc4D+z3vQ
fGOiB2cJwwEhNaWDNk95IGW5n5WF64ObqEYcFpokFyWur1o4maXi1KNTMFEwHQYD
VR0OBBYEFKO6NMRxipdePH6frAL8zA4vlUrRMB8GA1UdIwQYMBaAFKO6NMRxipde
PH6frAL8zA4vlUrRMA8GA1UdEwEB/wQFMAMBAf8wCgYIKoZIzj0EAwIDSAAwRQIg
XYulJlIdEJaj58GW085QwX6x3q2emzlns3++66sg1bsCIQCx71OOJjZW1fB6A8vh
c9tqElaq1Z6KVZ3MlZ1IgrVQpQ==
-----END CERTIFICATE-----
PEM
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
tcp = TCPServer.new("127.0.0.1", 0)
PORT = tcp.addr[1]
server = OpenSSL::SSL::SSLServer.new(tcp, ctx)

thread = Thread.new do
  loop do
    ssl = server.accept
    while (line = ssl.gets)
      break if line.strip.empty?
    end
    ssl.write("HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\nok")
    ssl.close
  rescue OpenSSL::SSL::SSLError, SystemCallError, IOError
    nil
  end
end

http = Net::HTTP.new("127.0.0.1", PORT)
http.use_ssl = true
begin
  http.get("/x")
  puts "default: connected"
rescue OpenSSL::SSL::SSLError => e
  puts "default: #{e.class}"
end

# with the CA trusted and verify_mode left alone, the host name is what is checked: the same store connects under
# the certificate's name, so the refusal of 127.0.0.1 is for the name and not the chain (the two engines word
# the refusal differently, so no message is printed)
store = OpenSSL::X509::Store.new
store.add_cert(OpenSSL::X509::Certificate.new(CA_PEM))
["127.0.0.1", "turn.jayang-dong.example"].each do |name|
  http = Net::HTTP.new(name, PORT)
  http.ipaddr = "127.0.0.1"
  http.use_ssl = true
  http.cert_store = store
  begin
    puts "trusted #{name}: #{http.get("/x").code}"
  rescue OpenSSL::SSL::SSLError
    puts "trusted #{name}: refused"
  end
end

http = Net::HTTP.new("127.0.0.1", PORT)
http.use_ssl = true
http.verify_mode = OpenSSL::SSL::VERIFY_NONE
res = http.get("/x")
puts "none: #{res.code} #{res.body}"

# a verify_mode that is no number raises, and the server is not trusted for it
["0", "none", false].each do |mode|
  http = Net::HTTP.new("127.0.0.1", PORT)
  http.use_ssl = true
  http.verify_mode = mode
  begin
    http.get("/x")
    puts "#{mode.inspect}: connected"
  rescue TypeError => e
    puts "#{mode.inspect}: #{e.class} #{e.message}"
  end
end

# a mode OpenSSL takes as 0 but that is not VERIFY_NONE still checks the host name
[0.5, Rational(1, 2), 0, 0.0].each do |mode|
  http = Net::HTTP.new("127.0.0.1", PORT)
  http.use_ssl = true
  http.verify_mode = mode
  begin
    puts "#{mode.inspect}: #{http.get("/x").code}"
  rescue OpenSSL::SSL::SSLError => e
    puts "#{mode.inspect}: #{e.class}"
  end
end

# once connected: a name with a leading "." is no subdomain pattern
c = OpenSSL::SSL::SSLContext.new
c.verify_mode = OpenSSL::SSL::VERIFY_NONE
c.verify_hostname = false
tls = OpenSSL::SSL::SSLSocket.new(TCPSocket.new("127.0.0.1", PORT), c)
tls.connect
["turn.jayang-dong.example", ".jayang-dong.example", ".example", "other.example", nil, :localhost, 5].each do |name|
  tls.post_connection_check(name)
  puts "#{name.inspect}: yes"
rescue OpenSSL::SSL::SSLError
  puts "#{name.inspect}: no"
rescue NoMethodError => e
  puts "#{name.inspect}: #{e.class}"
end
tls.close

# a to_int that answers 1 once and 0 afterwards keeps the verification it was set up with
class Flip
  def initialize = @asked = 0
  def to_int = (@asked += 1) == 1 ? 1 : 0
end
c = OpenSSL::SSL::SSLContext.new
c.verify_mode = Flip.new
tls = OpenSSL::SSL::SSLSocket.new(TCPSocket.new("127.0.0.1", PORT), c)
begin
  tls.connect
  puts "flip: connected"
rescue OpenSSL::SSL::SSLError => e
  puts "flip: #{e.class}"
end

# a context frozen by the program keeps the mode it was frozen with, for each socket
c = OpenSSL::SSL::SSLContext.new
c.verify_mode = Flip.new
c.freeze
2.times do
  tls = OpenSSL::SSL::SSLSocket.new(TCPSocket.new("127.0.0.1", PORT), c)
  begin
    tls.connect
    puts "frozen flip: connected"
  rescue OpenSSL::SSL::SSLError => e
    puts "frozen flip: #{e.class}"
  end
end
thread.kill
