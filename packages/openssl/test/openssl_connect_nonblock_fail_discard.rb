# A connect_nonblock that fails (the peer's certificate is not trusted)
# lets its handle go, as accept_nonblock and the blocking connect do: a
# sysclose after it shut down the unfinished connection, whose error stayed
# in the thread's OpenSSL queue, and the next read of another socket that
# would block raised that error where CRuby answers :wait_readable.
require "openssl"
require "socket"

key = OpenSSL::PKey::EC.generate("prime256v1")
cert = OpenSSL::X509::Certificate.new
cert.version = 2
cert.serial = 1
cert.subject = cert.issuer = OpenSSL::X509::Name.parse("/CN=localhost")
cert.public_key = key
cert.not_before = Time.now - 60
cert.not_after = Time.now + 3600
cert.sign(key, "SHA256")

sctx = OpenSSL::SSL::SSLContext.new
sctx.cert = cert
sctx.key = key
tcp = TCPServer.new("127.0.0.1", 0)
port = tcp.addr[1]
handlers = []
server = Thread.new do
  2.times do
    handlers << Thread.new(tcp.accept) do |sock|
      ssl = OpenSSL::SSL::SSLSocket.new(sock, sctx)
      begin
        ssl.accept
        ssl.write("x")
        sock.gets
      rescue OpenSSL::SSL::SSLError, IOError, SystemCallError
      end
      sock.close
    end
  end
end

def socket(port, store)
  ctx = OpenSSL::SSL::SSLContext.new
  ctx.set_params
  ctx.cert_store = store if store
  s = OpenSSL::SSL::SSLSocket.new(TCPSocket.new("127.0.0.1", port), ctx)
  s.hostname = "localhost"
  s
end

store = OpenSSL::X509::Store.new
store.add_cert(cert)
a = socket(port, store)
a.connect
p a.read(1)
b = socket(port, nil)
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
begin
  p a.read_nonblock(1, exception: false)
rescue OpenSSL::SSL::SSLError => e
  puts e.message
end
a.to_io.close
server.join
handlers.each(&:join)
puts "end"
