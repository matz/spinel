# SSLSocket#hostname= guards: reject NUL bytes (ArgumentError), empty and
# > 255-byte names (SSLError), and non-Strings (TypeError), while accepting nil
# to clear SNI / hostname checking, matching CRuby.
require "openssl"
require "socket"

key = OpenSSL::PKey::EC.generate("prime256v1")
cert = OpenSSL::X509::Certificate.new
cert.version = 2
cert.serial = 1
cert.subject = cert.issuer = OpenSSL::X509::Name.parse("/CN=db.internal.example")
cert.not_before = Time.at(1_700_000_000)
cert.not_after = Time.at(2_000_000_000)
cert.public_key = key
cert.sign(key, "SHA256")

store = OpenSSL::X509::Store.new
store.add_cert(cert)

sctx = OpenSSL::SSL::SSLContext.new
sctx.cert = cert
sctx.key = key
server = OpenSSL::SSL::SSLServer.new(TCPServer.new("127.0.0.1", 0), sctx)
port = server.addr[1]

# Initial hostname is nil; setter validation matches CRuby's exception classes.
probe_sock = TCPSocket.new("127.0.0.1", port)
probe_t = Thread.new do
  begin
    s = server.accept
    s.close
  rescue Exception
  end
end
probe_ssl = OpenSSL::SSL::SSLSocket.new(probe_sock)
p [:initial, probe_ssl.hostname]
[nil, "", "db.internal.example\x00.evil", "a" * 255, "a" * 256, 123, :sym].each do |val|
  label = val.is_a?(String) && val.bytesize > 30 ? "len=#{val.bytesize}" : val
  res = begin
    probe_ssl.hostname = val
    [:ok, probe_ssl.hostname.is_a?(String) && probe_ssl.hostname.bytesize > 30 ? "len=#{probe_ssl.hostname.bytesize}" : probe_ssl.hostname]
  rescue Exception => e
    [:err, e.class]
  end
  p [:set, label, res]
end

class HostStr
  def to_str = "tostr.example"
end
probe_ssl.hostname = HostStr.new
p [:set_to_str, probe_ssl.hostname]

# Mutating the input string after hostname= does not smuggle NUL or clear it.
mutable = String.new("db.internal.example")
probe_ssl.hostname = mutable
mutable.replace("db.internal.example\x00.evil")
p [:after_mutate, probe_ssl.hostname]

probe_sock.close
probe_t.join

# End-to-end connects: unset, nil, empty, matching, mismatch, embedded NUL,
# and a leading dot, which OpenSSL would read as "any subdomain".
[:unset, nil, "", "db.internal.example", "other.example", "db.internal.example\x00.evil", ".internal.example"].each do |host|
  t = Thread.new do
    begin
      s = server.accept
      s.write("ok\n")
      s.close
    rescue Exception
    end
  end
  cctx = OpenSSL::SSL::SSLContext.new
  cctx.verify_mode = OpenSSL::SSL::VERIFY_PEER
  cctx.verify_hostname = true
  cctx.cert_store = store
  sock = TCPSocket.new("127.0.0.1", port)
  stage = :hostname
  res = begin
    ssl = OpenSSL::SSL::SSLSocket.new(sock, cctx)
    ssl.hostname = host unless host == :unset
    stage = :connect
    ssl.connect
    line = ssl.gets
    ssl.close
    [:connected, line.chomp]
  rescue Exception => e
    [stage, e.class]
  ensure
    sock.close
  end
  t.join
  p [:connect, host, res]
end

# Post-hostname= mutations: SNI uses the snapshot, while verify_hostname checks
# the live String (failing rather than skipping on empty or embedded NUL).
[
  [:mutate_to_other, "db.internal.example", "other.example", true],
  [:mutate_to_other_novh, "db.internal.example", "other.example", false],
  [:mutate_to_empty, "db.internal.example", "", true],
  [:mutate_to_empty_novh, "db.internal.example", "", false],
  [:mutate_to_nul, "db.internal.example", "db.internal.example\x00.evil", true],
  [:mutate_to_nul_novh, "db.internal.example", "db.internal.example\x00.evil", false],
  [:mutate_to_dot, "db.internal.example", ".internal.example", true],
  [:mutate_to_match, "other.example", "db.internal.example", true]
].each do |label, initial, mutated, vh|
  t = Thread.new do
    begin
      s = server.accept
      s.write("ok\n")
      s.close
    rescue Exception
    end
  end
  cctx = OpenSSL::SSL::SSLContext.new
  cctx.verify_mode = OpenSSL::SSL::VERIFY_PEER
  cctx.verify_hostname = vh
  cctx.cert_store = store
  sock = TCPSocket.new("127.0.0.1", port)
  res = begin
    ssl = OpenSSL::SSL::SSLSocket.new(sock, cctx)
    h = String.new(initial)
    ssl.hostname = h
    h.replace(mutated)
    ssl.connect
    line = ssl.gets
    ssl.close
    [:connected, line.chomp, ssl.hostname]
  rescue Exception => e
    [:err, e.class]
  ensure
    sock.close
  end
  t.join
  p [label, res]
end

server.close
