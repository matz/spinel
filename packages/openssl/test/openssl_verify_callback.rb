# SSLContext#verify_callback and #verify_depth on a client handshake: the
# callback gets preverify_ok and a store context for each certificate, its
# answer decides that certificate whatever preverify_ok was, and it is not
# called when the context does not verify the peer. Covers an untrusted
# certificate the callback accepts or refuses, a trusted one it refuses
# (certificate rejected), an exception in the callback, and the accessors'
# defaults.
require "openssl"
require "socket"
require "tmpdir"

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

def run_case(label, setup)
  server = TCPServer.new("127.0.0.1", 0)
  port = server.addr[1]
  sctx = OpenSSL::SSL::SSLContext.new
  sctx.add_certificate(DEFAULT_CERT, DEFAULT_KEY)
  t = Thread.new do
    sock = server.accept
    ssl = OpenSSL::SSL::SSLSocket.new(sock, sctx)
    begin
      ssl.accept
    rescue StandardError
    ensure
      ssl.close rescue nil
    end
  end
  cctx = OpenSSL::SSL::SSLContext.new
  cctx.verify_mode = OpenSSL::SSL::VERIFY_PEER
  cctx.verify_hostname = false
  setup.call(cctx)
  c = TCPSocket.new("127.0.0.1", port)
  cs = OpenSSL::SSL::SSLSocket.new(c, cctx)
  begin
    cs.connect
    puts "#{label}: connected"
  rescue StandardError => e
    puts "#{label}: #{e.class}"
  end
  cs.close rescue nil
  t.join(5)
end

def log_store(ok, sc)
  "ok=#{ok} error=#{sc.error} depth=#{sc.error_depth} " \
    "message=#{sc.error_string} subject=#{sc.current_cert.subject} chain=#{sc.chain.size}"
end

p OpenSSL::SSL::SSLContext.new.verify_callback
p OpenSSL::SSL::SSLContext.new.verify_depth

ctx = OpenSSL::SSL::SSLContext.new
ctx.verify_depth = 1
p ctx.verify_depth
params_ctx = OpenSSL::SSL::SSLContext.new
params_ctx.set_params(verify_depth: 4, verify_callback: lambda { |ok, sc| ok })
p params_ctx.verify_depth
p params_ctx.verify_callback.class

run_case("untrusted, callback accepts", lambda { |c|
  c.verify_callback = lambda { |ok, sc| puts "  #{log_store(ok, sc)}"; true }
})
run_case("untrusted, callback refuses", lambda { |c|
  c.verify_callback = lambda { |ok, sc| puts "  #{log_store(ok, sc)}"; false }
})
run_case("untrusted, callback nil", lambda { |c|
  c.verify_callback = lambda { |ok, sc| puts "  #{log_store(ok, sc)}"; nil }
})
run_case("untrusted, no callback", lambda { |c| })

Dir.mktmpdir do |dir|
  ca = File.join(dir, "ca.pem")
  File.write(ca, DEFAULT_CERT_PEM)
  run_case("trusted, callback accepts", lambda { |c|
    c.ca_file = ca
    c.verify_callback = lambda { |ok, sc| puts "  #{log_store(ok, sc)}"; true }
  })
  run_case("trusted, callback refuses", lambda { |c|
    c.ca_file = ca
    c.verify_callback = lambda { |ok, sc| puts "  #{log_store(ok, sc)}"; false }
  })
end

run_case("untrusted, callback raises", lambda { |c|
  c.verify_callback = lambda { |ok, sc| raise ArgumentError, "refused" }
})

# A store context read after its callback has returned raises, as CRuby's does.
kept = nil
run_case("store context kept", lambda { |c|
  c.verify_callback = lambda { |ok, sc| kept = sc; true }
})
[
  lambda { kept.error },
  lambda { kept.error_string },
  lambda { kept.error_depth },
  lambda { kept.current_cert },
  lambda { kept.error = 0 },
].each do |read|
  begin
    read.call
    puts "no error"
  rescue RuntimeError => e
    puts "#{e.class}: #{e.message}"
  end
end

# A copy of a store context, and a frozen one, after the callback has returned
# raise as the original does, and copying a store context raises NoMethodError
# as CRuby's does.
copied = nil
run_case("store context copied", lambda { |c|
  c.verify_callback = lambda { |ok, sc|
    begin
      sc.dup
    rescue NoMethodError => e
      puts "dup in callback: #{e.message}"
    end
    begin
      sc.clone
    rescue NoMethodError => e
      puts "clone in callback: #{e.message}"
    end
    kept_for_copy = sc
    kept_for_copy.freeze
    copied = kept_for_copy
    true
  }
})
begin
  copied.error
  puts "frozen: no error"
rescue RuntimeError => e
  puts "frozen after callback: #{e.message}"
end

# A verify_depth outside the C int range raises RangeError when the socket is
# made, as CRuby's does.
[2**32, -(2**31) - 1].each do |depth|
  ctx = OpenSSL::SSL::SSLContext.new
  ctx.verify_depth = depth
  srv = TCPServer.new("127.0.0.1", 0)
  begin
    OpenSSL::SSL::SSLSocket.new(srv, ctx)
    puts "depth #{depth}: no error"
  rescue RangeError => e
    puts "depth #{depth}: #{e.class}: #{e.message}"
  end
end
