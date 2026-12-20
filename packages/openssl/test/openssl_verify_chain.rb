# SSLContext#verify_depth against a chain longer than the depth, and
# SSLContext#verify_callback on a server that asks for a client certificate.
# The chain is a root, an intermediate and a leaf, built with basicConstraints
# so OpenSSL takes the two above the leaf as CAs. The client trusts the root
# through ca_file. A throw out of a client callback rejects the certificate
# and is not unwound to the caller, as in CRuby 4.0.10.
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

# One handshake: the server sends the leaf and the intermediate. The client
# trusts the root through ca, and the setup blocks adjust each context. The
# result is what each side saw, "connected" or "accepted", or the error class.
def handshake(ca, server_setup: nil, client_setup: nil)
  srv = TCPServer.new("127.0.0.1", 0)
  sctx = OpenSSL::SSL::SSLContext.new
  sctx.add_certificate(LEAF, LEAF_KEY, [INTER])
  sctx.min_version = OpenSSL::SSL::TLS1_3_VERSION
  sctx.max_version = OpenSSL::SSL::TLS1_3_VERSION
  sctx.ca_file = ca
  server_setup.call(sctx) if server_setup
  srv_result = "none"
  t = Thread.new do
    s = srv.accept
    begin
      OpenSSL::SSL::SSLSocket.new(s, sctx).accept
      srv_result = "accepted"
    rescue StandardError => e
      srv_result = "error #{e.class}"
    end
  end
  cctx = OpenSSL::SSL::SSLContext.new
  cctx.verify_mode = OpenSSL::SSL::VERIFY_PEER
  cctx.verify_hostname = false
  cctx.ca_file = ca
  cctx.min_version = OpenSSL::SSL::TLS1_3_VERSION
  cctx.max_version = OpenSSL::SSL::TLS1_3_VERSION
  client_setup.call(cctx) if client_setup
  cs = OpenSSL::SSL::SSLSocket.new(TCPSocket.new("127.0.0.1", srv.addr[1]), cctx)
  cli_result = catch(:out) do
    begin
      cs.connect
      "connected"
    rescue StandardError => e
      "error #{e.class}"
    end
  end
  t.join(5)
  cs.close rescue nil
  [cli_result, srv_result]
end

Dir.mktmpdir do |dir|
  ca = File.join(dir, "root.pem")
  File.write(ca, ROOT_PEM)

  [nil, 0, 1, 2].each do |depth|
    cli, srv = handshake(ca, client_setup: lambda { |c| c.verify_depth = depth })
    puts "depth=#{depth.inspect}: client=#{cli} server=#{srv}"
  end

  seen = []
  cli, srv = handshake(ca,
    server_setup: lambda { |s|
      s.verify_mode = OpenSSL::SSL::VERIFY_PEER
      s.verify_callback = lambda { |ok, sc| seen << [ok, sc.error, sc.current_cert.subject.to_s]; ok }
    },
    client_setup: lambda { |c| c.add_certificate(LEAF, LEAF_KEY, [INTER]) })
  puts "server callback accepts: client=#{cli} server=#{srv}"
  p seen

  seen = []
  cli, srv = handshake(ca,
    server_setup: lambda { |s|
      s.verify_mode = OpenSSL::SSL::VERIFY_PEER
      s.verify_callback = lambda { |ok, sc| seen << sc.error; false }
    },
    client_setup: lambda { |c| c.add_certificate(LEAF, LEAF_KEY, [INTER]) })
  puts "server callback refuses: client=#{cli} server=#{srv}"
  p seen

  cli, srv = handshake(ca, client_setup: lambda { |c|
    c.verify_callback = lambda { |ok, sc| throw :out, :thrown }
  })
  puts "client throw: client=#{cli} server=#{srv}"
  # A callback that runs a whole handshake of its own: each callback reads the
  # store context it was given before and after the nested one, so a record
  # that another call overwrote would show here.
  outer_seen = []
  inner_seen = []
  cli, srv = handshake(ca, client_setup: lambda { |c|
    c.verify_callback = lambda { |ok, sc|
      outer_seen << [ok, sc.error]
      inner_cli, inner_srv = handshake(ca, client_setup: lambda { |ic|
        ic.verify_callback = lambda { |iok, isc| inner_seen << [iok, isc.error]; true }
      })
      outer_seen << [ok, sc.error]
      inner_seen << inner_cli
      true
    }
  })
  puts "nested: client=#{cli} server=#{srv}"
  p outer_seen
  p inner_seen
end

