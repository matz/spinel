# spinel: not-cruby -- SSLSocket#sysclose during servername_cb varies between OpenSSL 3.x and 4.x in CRuby; Spinel defers SSL_free and raises OpenSSL::SSL::SSLError
require "openssl"
require "socket"

DEFAULT_CERT_PEM = <<~PEM
-----BEGIN CERTIFICATE-----
MIIBITCByaADAgECAgEBMAoGCCqGSM49BAMCMBoxGDAWBgNVBAMMD2RlZmF1bHQu
ZXhhbXBsZTAgFw0yNjAxMDEwMDAwMDBaGA8yMTI2MDEwMTAwMDAwMFowGjEYMBYG
A1UEAwwPZGVmYXVsdC5leGFtcGxlMFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAE
rbmAJr3Y8xcfgcyoUFmjKkWcTeN+Px8bhI5D497U+3/oS/+TA8XQQZ/UL+DTH6c8
+IxHhSEd9zEYAnuXfJ2YojAKBggqhkjOPQQDAgNHADBEAiA71RI8YJj34fypg2qu
suM9jcObFS40RKNn9kSHUsCOCgIgEzbyPe3QPyeEu+G5k3n5GYvm3OjIPnOK41HF
UjBf3g8=
-----END CERTIFICATE-----
PEM

DEFAULT_KEY_PEM = <<~PEM
-----BEGIN EC PRIVATE KEY-----
MHcCAQEEIC4AeYfNujUYKy7m00QNil+gRI9dJ5Xv7vA1HPfdO61YoAoGCCqGSM49
AwEHoUQDQgAErbmAJr3Y8xcfgcyoUFmjKkWcTeN+Px8bhI5D497U+3/oS/+TA8XQ
QZ/UL+DTH6c8+IxHhSEd9zEYAnuXfJ2Yog==
-----END EC PRIVATE KEY-----
PEM

DEFAULT_CERT = OpenSSL::X509::Certificate.new(DEFAULT_CERT_PEM)
DEFAULT_KEY = OpenSSL::PKey.read(DEFAULT_KEY_PEM)

# Closing the SSLSocket inside servername_cb (blocking accept and non-blocking
# accept_nonblock after :wait_readable) must not UAF the active SSL* or leak
# callback registrations.
[false, true].each do |nonblock|
  server = TCPServer.new("127.0.0.1", 0)
  port = server.addr[1]
  ready = Queue.new
  sctx = OpenSSL::SSL::SSLContext.new
  sctx.cert = DEFAULT_CERT
  sctx.key = DEFAULT_KEY
  sctx.servername_cb = proc do |ssl, _name|
    ssl.sysclose
    ssl.sysclose
    nil
  end
  t = Thread.new do
    sock = server.accept
    ssl = OpenSSL::SSL::SSLSocket.new(sock, sctx)
    begin
      if nonblock
        r0 = ssl.accept_nonblock(exception: false)
        ready.push(r0 == :wait_readable)
        loop do
          break if r0 == ssl
          if r0 == :wait_readable
            IO.select([sock])
          else
            IO.select(nil, [sock])
          end
          r0 = ssl.accept_nonblock(exception: false)
        end
      else
        ready.push(true)
        ssl.accept
      end
      "ok"
    rescue => e
      "err:#{e.class}"
    ensure
      sock.close unless sock.closed?
    end
  end

  cctx = OpenSSL::SSL::SSLContext.new
  cctx.verify_mode = OpenSSL::SSL::VERIFY_NONE
  csock = TCPSocket.new("127.0.0.1", port)
  ready.pop
  cssl = OpenSSL::SSL::SSLSocket.new(csock, cctx)
  cssl.hostname = "default.example"
  begin
    cssl.connect
  rescue => _e
  ensure
    begin
      cssl.close
    rescue => _e
    end
    csock.close unless csock.closed?
  end
  sres = t.value
  server.close
  leaked = defined?(OpenSSL::SSL::ALPN_SOCKETS) ? !OpenSSL::SSL::ALPN_SOCKETS.empty? : false
  puts "sysclose_in_sni_cb_nb=#{nonblock}: server=#{sres} leaked=#{leaked}"
end
