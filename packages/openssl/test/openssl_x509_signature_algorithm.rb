# X509::Certificate#signature_algorithm: the signature algorithm name OpenSSL
# records for RSA, ECDSA (P-256 and P-384), and Ed25519 certificates, loaded
# from PEM/DER, built and signed in Ruby, and read off SSLSocket#peer_cert.
require "openssl"
require "socket"

ED25519_CERT_PEM = <<~PEM
-----BEGIN CERTIFICATE-----
MIHiMIGVoAMCAQICAQEwBQYDK2VwMBoxGDAWBgNVBAMMD2VkMjU1MTkuZXhhbXBs
ZTAgFw0yNjAxMDEwMDAwMDBaGA8yMTI2MDEwMTAwMDAwMFowGjEYMBYGA1UEAwwP
ZWQyNTUxOS5leGFtcGxlMCowBQYDK2VwAyEAXompFYfSPUd9xHWxdWZpZwUTynX2
6vHD3I6UI+dCYfUwBQYDK2VwA0EADOVarK8FSpMme65OOymxxKwvEh+zW1IUybYX
I+YpVv+GqFtFqqkdXfEecIDgKivTCzwYsPE7PZeZ5AZ0iWyPAw==
-----END CERTIFICATE-----
PEM

EC384_CERT_PEM = <<~PEM
-----BEGIN CERTIFICATE-----
MIIBWzCB4qADAgECAgEBMAoGCCqGSM49BAMDMBgxFjAUBgNVBAMMDWVjMzg0LmV4
YW1wbGUwIBcNMjYwMTAxMDAwMDAwWhgPMjEyNjAxMDEwMDAwMDBaMBgxFjAUBgNV
BAMMDWVjMzg0LmV4YW1wbGUwdjAQBgcqhkjOPQIBBgUrgQQAIgNiAASUmXOKWXtk
wpQNpHXxvmAfnPsiOxusqBXh6AXDbZe5RSns+DUBjSjkjk4ILcLkMf7utKrL2hMZ
Vy8wqdF7PwuRWdGwIX7ISjrOYMpNy0DscuTD8huQv3DjSaai23rMuV4wCgYIKoZI
zj0EAwMDaAAwZQIxAJ7dAeqEEai02jOJLN2mgYKnoZWQjzVURUppG4bREv2K9yqV
i70bi0KD86oSv5lSbwIwHi3zxVDVqhvr4+QgXxwCS73gC9H7KPsMQmg2DTFGx4oG
pvYgm48w4AD0YHtC8zPF
-----END CERTIFICATE-----
PEM

RSA_SHA256_CERT_PEM = <<~PEM
-----BEGIN CERTIFICATE-----
MIICtTCCAZ2gAwIBAgIBATANBgkqhkiG9w0BAQsFADAdMRswGQYDVQQDDBJyc2Ff
c2hhMjU2LmV4YW1wbGUwIBcNMjYwMTAxMDAwMDAwWhgPMjEyNjAxMDEwMDAwMDBa
MB0xGzAZBgNVBAMMEnJzYV9zaGEyNTYuZXhhbXBsZTCCASIwDQYJKoZIhvcNAQEB
BQADggEPADCCAQoCggEBANgfCRPabPV2S8kRB7NjbgNVyZ75lQ6dJGfKjEmfNcdi
8d/94W/0pMSee9gyKWuaC6Wl9minHdegfudXvYiKAqPSsaESUiC3HopLQojsYjcZ
7tKQtKDTz0me9wdoSi1Mr2vi3V+A1jKsQRwPlDnCMD67tVR0nAszKDzZdQUDR5PM
KQs7wDdzDF21M7F+OD0YvZQDCeGtNZm6eAlkULHO5/UZfaBK+qC2IJv6zRjZb5nc
azGH1j8EVEGGBjXH3ve6EA0YiB7NcUtLe7enTHYx0B+bpXjum7oMlSSer5F3AR6j
7NSZHe9BJqQ1FqCr4HQ+FQJ0qq9h+JZiwlb3n/9jX7MCAwEAATANBgkqhkiG9w0B
AQsFAAOCAQEAGkycYkkUjafTvI5Vf2N5S9bt4VSjQ24wgpPVX/K+sLFAjBztJ8qZ
XomWz+zTnMI9NqayRTLBq6exEpl5EfiooODlbWyUEY41r+N4UJK/UMQvGdAR6KY1
1YBiigRrglt74NU2QIQrSbOZ9pIuxbuliBy6jO3Kl9pRNyKKgrfrjGadJew4lJp9
sjDHj/gQfTuTIEG+Eq/L6PlYNnlTvUwj0YYrCTC4SqcTPPQAZgHVvZ7YjDiPhX4V
ldDOsZodPa9Z9OhUU7KKR/FYbyo+Wqd5L8jAEF3XEXnXSyLTDLrzHcpwVb5yAcaa
sAxxh0VH09buku70l7J6VoeHIaAgjlOTQw==
-----END CERTIFICATE-----
PEM

RSA_SHA512_CERT_PEM = <<~PEM
-----BEGIN CERTIFICATE-----
MIICrTCCAZWgAwIBAgIBAjANBgkqhkiG9w0BAQ0FADAZMRcwFQYDVQQDDA5yc2E1
MTIuZXhhbXBsZTAgFw0yNjAxMDEwMDAwMDBaGA8yMTI2MDEwMTAwMDAwMFowGTEX
MBUGA1UEAwwOcnNhNTEyLmV4YW1wbGUwggEiMA0GCSqGSIb3DQEBAQUAA4IBDwAw
ggEKAoIBAQDURvycsgQfqzajD+4B1T95SrKtxKXXeRvsRBxtRzXamq3ws7YDeJ8l
BuXDbe96NTIGJNmc5qNmUcB0Rx1+SCJYJcfmG+zRXKWV3M/x9VlzNzGrgm+dmQmq
sxvG2p38Up8uq/OgZMUiYZNAdG43COgsDRxkFRp5isvtNS8OVys135wR2W1HB8MG
a77q5TiEoXyZkU73FtN9+6jM5apRHxZwgpdfD8zmM/Fnd025e2GV9Mfgi3LTrAq5
mBgrwT8YaNjpqI/XrFnBhcbdV+m4ZmcAc5fFF4I7y7WkH5NmMCK3MlrKNdSPHyHJ
RViLIiJ3vFvFE6ipfvZXd1Fxww04MmNDAgMBAAEwDQYJKoZIhvcNAQENBQADggEB
AFmG0R7UeyVyPvmoB2Xvoa0eLlG5VR35I44OvrpD4UPcalbblZBpeVRrJnxDc8G8
W3GA28dZCpQml57eU9FJ9Jk6TdSaKjNDbrTqNfPYX61KqOoNUVhwtkHD/1ndMMli
dllztA5VBcMVofGDO2xqZsOIGsJl1q8CBH0oEwB5/23FDcBnlTKMowEd/shJgo+8
qff2eYudNWAS4xcmmWLnW1834AhtkU1shBl3F4lfUoQnKxmJe6DdKtCfKMv5APRh
9axsO8JAj9AJENCzDbi8iZLzwkcU6z8bO41fpXeED6bFXre97c1Me6KUfWrr05dd
fr4JfmwvBl4Cj46A19r6RU4=
-----END CERTIFICATE-----
PEM

# DER certificate whose TBS signature algorithm (ecdsa-with-SHA256) differs from
# its outer signatureAlgorithm (ecdsa-with-SHA384): returns the TBS algorithm.
MISMATCH_TBS_OUTER_HEX =
  "308201183081bfa003020102020101300a06082a8648ce3d0403023016311430120603550403" \
  "0c0b6f64642e6578616d706c65301e170d3233313131343232313332305a170d333330353138" \
  "3033333332305a30163114301206035504030c0b6f64642e6578616d706c653059301306072a" \
  "8648ce3d020106082a8648ce3d03010703420004c1a57123618837a6b5179ca8b8e51a17177a" \
  "4d1184e746c914118669b5f11429e6b74d439f2ed18fb3b4612837d9545533b078fa1c1f2db1" \
  "f8e9bb3d92bd43a9300a06082a8648ce3d0403030348003045022037e64bfa42a6abe1cf47e6" \
  "15451b31822064f7fd37691bc14a5183d6bbf53ac70221009efb51b5def5e319a04f26134ee2" \
  "3adcc6004ed6d84bb4afb200adecc8a52c7b"

def build_cert(key, digest, cn)
  cert = OpenSSL::X509::Certificate.new
  cert.version = 2
  cert.serial = 1
  cert.subject = cert.issuer = OpenSSL::X509::Name.parse("/CN=#{cn}")
  cert.not_before = Time.at(1_700_000_000)
  cert.not_after = Time.at(2_000_000_000)
  cert.public_key = key
  cert.sign(key, digest)
  cert
end

# Unsigned certificate raises OpenSSLError, as CRuby does.
unsigned = OpenSSL::X509::Certificate.new
begin
  unsigned.signature_algorithm
  p :unexpected
rescue OpenSSL::OpenSSLError => e
  p e.class
end

# Loaded PEM and DER certificates: RSA, ECDSA P-384, and Ed25519.
rsa256_loaded = OpenSSL::X509::Certificate.new(RSA_SHA256_CERT_PEM)
rsa512_loaded = OpenSSL::X509::Certificate.new(RSA_SHA512_CERT_PEM)
ec384_loaded = OpenSSL::X509::Certificate.new(EC384_CERT_PEM)
ed_loaded = OpenSSL::X509::Certificate.new(ED25519_CERT_PEM)
p [rsa256_loaded.signature_algorithm, rsa512_loaded.signature_algorithm]
p [ec384_loaded.signature_algorithm, ed_loaded.signature_algorithm]
p OpenSSL::X509::Certificate.new(ed_loaded.to_der).signature_algorithm
p OpenSSL::X509::Certificate.new([MISMATCH_TBS_OUTER_HEX].pack("H*")).signature_algorithm

# Built and signed certificates: ECDSA P-256 and ECDSA P-384.
ec256 = OpenSSL::PKey::EC.generate("prime256v1")
ec384 = OpenSSL::PKey::EC.generate("secp384r1")
c256 = build_cert(ec256, "SHA256", "p256.example")
c384 = build_cert(ec384, "SHA384", "p384.example")
p [c256.signature_algorithm, c384.signature_algorithm]

# Mutating another field keeps the old algorithm; re-signing updates it.
c256.subject = OpenSSL::X509::Name.parse("/CN=p256-2.example")
p c256.signature_algorithm
c256.sign(ec256, "SHA384")
p c256.signature_algorithm

# Each call returns a fresh String; mutating it does not affect later calls.
alg = c384.signature_algorithm
alg << "-mutated"
p c384.signature_algorithm

# Peer certificate read over a TLS handshake (channel binding path).
sctx = OpenSSL::SSL::SSLContext.new
sctx.cert = c384
sctx.key = ec384
server = OpenSSL::SSL::SSLServer.new(TCPServer.new("127.0.0.1", 0), sctx)
port = server.addr[1]
t = Thread.new do
  ssl = server.accept
  ssl.write("ok\n")
  ssl.close
end
cctx = OpenSSL::SSL::SSLContext.new
cctx.verify_mode = OpenSSL::SSL::VERIFY_NONE
sock = TCPSocket.new("127.0.0.1", port)
ssl = OpenSSL::SSL::SSLSocket.new(sock, cctx)
ssl.connect
p ssl.peer_cert.signature_algorithm
ssl.gets
ssl.close
sock.close
t.join
server.close
