# Two handshakes on one thread, each on its own fiber. Each verify callback
# yields once before it reads its store context, and the fibers are resumed in
# turn until both have finished. Fiber A trusts the root and accepts every
# certificate. Fiber B does not trust the root, accepts the first certificate
# it is shown, and refuses the leaf. Each callback should read its own store
# context, so A sees no error and B sees the untrusted root's error on its first
# call, and each handshake's verdict is its own.
require "openssl"
require "socket"
require "tmpdir"

CHAIN_PEM = <<~PEM
-----BEGIN CERTIFICATE-----
MIIBIDCByKADAgECAgEBMAoGCCqGSM49BAMCMA8xDTALBgNVBAMMBHJvb3QwIBcN
MjYwMTAxMDAwMDAwWhgPMjA5OTAxMDEwMDAwMDBaMA8xDTALBgNVBAMMBHJvb3Qw
WTATBgcqhkjOPQIBBggqhkjOPQMBBwNCAARiqtqxSppcaQislMHWSKWtdWTItO12
VDHDxN3RV1CO5Y0XIKYqDgTjhlqjLG37CdDrhTbvVBqQnQzdpkyFbF2XoxMwETAP
BgNVHRMBAf8EBTADAQH/MAoGCCqGSM49BAMCA0cAMEQCIFm+mNBXSvp+uOvmcWwP
dfGI+anZQonRfZxC82Lq0OceAiBL1gS8C7aSz6LVAzwKxIh5b5i/lfcdxfRSyApz
pBJK8Q==
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIIBIjCByaADAgECAgECMAoGCCqGSM49BAMCMA8xDTALBgNVBAMMBHJvb3QwIBcN
MjYwMTAxMDAwMDAwWhgPMjA5OTAxMDEwMDAwMDBaMBAxDjAMBgNVBAMMBWludGVy
MFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAEpWNN1+Rmrv7LTyMw0Au0/pTdsI7H
z57l7PHgI8KTu3pPvOy9M4QYcFRskaZfnRwRjkCxdC3qMdc85DImkVZQ7KMTMBEw
DwYDVR0TAQH/BAUwAwEB/zAKBggqhkjOPQQDAgNIADBFAiEAtQCQtcJjVW3WfBM6
Exo83+nYSEHK6V2GJIyMgD3VdcECIGoO9bQBq8IplQy+4jZk0MQP4S5EOb6J/PTB
QNR1VY1R
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIIBOTCB4aADAgECAgEDMAoGCCqGSM49BAMCMBAxDjAMBgNVBAMMBWludGVyMCAX
DTI2MDEwMTAwMDAwMFoYDzIwOTkwMTAxMDAwMDAwWjAUMRIwEAYDVQQDDAlsb2Nh
bGhvc3QwWTATBgcqhkjOPQIBBggqhkjOPQMBBwNCAARQCyudeF4ZKt8eZVORvkFu
kMIZ/4cqwz1XdgqqrSv/GCVk41uPaZsSvNE6rxwLu9BpI8Ne8k1qwH7BKG2xtPQ1
oyYwJDAMBgNVHRMBAf8EAjAAMBQGA1UdEQQNMAuCCWxvY2FsaG9zdDAKBggqhkjO
PQQDAgNHADBEAiATE/8hv7rE9N4xvGZSkJz2maouYcbez5YOFLSos9i6TwIgWHO0
6LcA10uOqaNZA4uO3p10VbkdxtDuEhBd9SqkwV0=
-----END CERTIFICATE-----
-----BEGIN EC PRIVATE KEY-----
MHcCAQEEIDTTMnk3NFQ4JskVTcf3WRVJeN1JxHZ9gV07FM378CweoAoGCCqGSM49
AwEHoUQDQgAEUAsrnXheGSrfHmVTkb5BbpDCGf+HKsM9V3YKqq0r/xglZONbj2mb
ErzROq8cC7vQaSPDXvJNasB+wShtsbT0NQ==
-----END EC PRIVATE KEY-----
PEM

ROOT_PEM, INTER_PEM, LEAF_PEM, LEAF_KEY_PEM = CHAIN_PEM.scan(/-----BEGIN [A-Z ]+-----.*?-----END [A-Z ]+-----\n/m)
ROOT = OpenSSL::X509::Certificate.new(ROOT_PEM)
INTER = OpenSSL::X509::Certificate.new(INTER_PEM)
LEAF = OpenSSL::X509::Certificate.new(LEAF_PEM)
LEAF_KEY = OpenSSL::PKey.read(LEAF_KEY_PEM)

def chain_server
  srv = TCPServer.new("127.0.0.1", 0)
  sctx = OpenSSL::SSL::SSLContext.new
  sctx.add_certificate(LEAF, LEAF_KEY, [INTER])
  sctx.min_version = OpenSSL::SSL::TLS1_3_VERSION
  sctx.max_version = OpenSSL::SSL::TLS1_3_VERSION
  verdict = "none"
  t = Thread.new do
    s = srv.accept
    begin
      OpenSSL::SSL::SSLSocket.new(s, sctx).accept
      verdict = "accepted"
    rescue StandardError => e
      verdict = "error #{e.class}"
    end
  end
  [srv, t, lambda { verdict }]
end

Dir.mktmpdir do |dir|
  ca = File.join(dir, "root.pem")
  File.write(ca, ROOT_PEM)
  log = []

  srv_a, thread_a, verdict_a = chain_server
  srv_b, thread_b, verdict_b = chain_server

  fiber_a = Fiber.new do
    cctx = OpenSSL::SSL::SSLContext.new
    cctx.verify_mode = OpenSSL::SSL::VERIFY_PEER
    cctx.verify_hostname = false
    cctx.ca_file = ca
    cctx.min_version = OpenSSL::SSL::TLS1_3_VERSION
    cctx.max_version = OpenSSL::SSL::TLS1_3_VERSION
    cctx.verify_callback = lambda { |ok, sc|
      log << ["a", "before", ok, sc.error, sc.current_cert.subject.to_s]
      Fiber.yield
      log << ["a", "after", ok, sc.error, sc.current_cert.subject.to_s]
      true
    }
    cs = OpenSSL::SSL::SSLSocket.new(TCPSocket.new("127.0.0.1", srv_a.addr[1]), cctx)
    begin
      cs.connect
      log << ["a", "verdict", "connected"]
    rescue StandardError => e
      log << ["a", "verdict", "error #{e.class}"]
    end
    cs.close rescue nil
  end

  fiber_b = Fiber.new do
    cctx = OpenSSL::SSL::SSLContext.new
    cctx.verify_mode = OpenSSL::SSL::VERIFY_PEER
    cctx.verify_hostname = false
    cctx.min_version = OpenSSL::SSL::TLS1_3_VERSION
    cctx.max_version = OpenSSL::SSL::TLS1_3_VERSION
    cctx.verify_callback = lambda { |ok, sc|
      log << ["b", "before", ok, sc.error, sc.current_cert.subject.to_s]
      Fiber.yield
      log << ["b", "after", ok, sc.error, sc.current_cert.subject.to_s]
      sc.current_cert.subject.to_s != "/CN=localhost"
    }
    cs = OpenSSL::SSL::SSLSocket.new(TCPSocket.new("127.0.0.1", srv_b.addr[1]), cctx)
    begin
      cs.connect
      log << ["b", "verdict", "connected"]
    rescue StandardError => e
      log << ["b", "verdict", "error #{e.class}"]
    end
    cs.close rescue nil
  end

  while fiber_a.alive? || fiber_b.alive?
    fiber_a.resume if fiber_a.alive?
    fiber_b.resume if fiber_b.alive?
  end
  thread_a.join(5)
  thread_b.join(5)
  log.each { |entry| p entry }
  puts "server a: #{verdict_a.call}"
  puts "server b: #{verdict_b.call}"
end
