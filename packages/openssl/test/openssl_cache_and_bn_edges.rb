# spinel: int64
require "openssl"
require "socket"
require "tmpdir"

# 1. OpenSSL::BN: <=>, to_s(10/16/2/0), and BN.new across small, 63/64-bit, and 256-bit boundaries
bn_vals = [
  0, 1, -1, 7, -7, 15, -15, 16, -16, 127, -127, 128, -128, 255, -255, 256, -256,
  4611686018427387903, 4611686018427387904, -4611686018427387904,
  9223372036854775807, -9223372036854775807,
  -9223372036854775808, 9223372036854775808, -9223372036854775809,
  115792089237316195423570985008687907853269984665640564039457584007913129639935,
  -115792089237316195423570985008687907853269984665640564039457584007913129639935,
]

bns = bn_vals.map { |v| OpenSSL::BN.new(v) }

# Pairwise <=> across BN<=>BN and BN<=>Integer (covers int/int, bigint/bigint, int/bigint, bigint/int)
cmp_ok = true
bn_vals.each_with_index do |a, i|
  bn_vals.each_with_index do |b, j|
    want = a <=> b
    cmp_ok = false unless (bns[i] <=> bns[j]) == want
    cmp_ok = false unless (bns[i] <=> b) == want
  end
end
puts "bn_cmp_all=#{cmp_ok}"

# TypeError on non-integer compare
[nil, "7", 7.0].each do |bad|
  begin
    OpenSSL::BN.new(7) <=> bad
    puts "bn_cmp_err=MISSED"
  rescue TypeError => e
    puts "bn_cmp_err=#{e.class}"
  end
end

# to_s(10), to_s(16), to_s(2), to_s(0) + BN.new round-trips
bn_vals.each do |v|
  bn = OpenSSL::BN.new(v)
  s10 = bn.to_s(10)
  s16 = bn.to_s(16)
  s2  = bn.to_s(2)
  s0  = bn.to_s(0)
  puts "#{v}|10=#{s10}|16=#{s16}|2=#{s2.unpack1("H*")}|0=#{s0.unpack1("H*")}"
  raise "rt10 #{v}" unless OpenSSL::BN.new(s10, 10).to_i == v
  raise "rt16 #{v}" unless OpenSSL::BN.new(s16, 16).to_i == v
  raise "rt2 #{v}"  unless OpenSSL::BN.new(s2, 2).to_s(10) == s10.delete_prefix("-")
  raise "rt0 #{v}"  unless OpenSSL::BN.new(s0, 0).to_i == v
end

# Invalid radix error
begin
  OpenSSL::BN.new(7).to_s(8)
  puts "bn_radix_err=MISSED"
rescue ArgumentError => e
  puts "bn_radix_err=#{e.class}"
end

# Arithmetic on .to_i across small and boundary BN.new results
puts "bn_arith_small=#{OpenSSL::BN.new("1").to_i + 2}"
puts "bn_arith_62=#{OpenSSL::BN.new("4611686018427387904").to_i == 4611686018427387904}"
puts "bn_arith_63m1=#{OpenSSL::BN.new("9223372036854775807").to_i == 9223372036854775807}"
puts "bn_arith_63=#{OpenSSL::BN.new("9223372036854775808").to_i == 9223372036854775808}"
puts "bn_arith_neg63=#{OpenSSL::BN.new("-9223372036854775808").to_i == -9223372036854775808}"

# 2. OpenSSL::Digest & OpenSSL::HMAC (upper/lowercase, empty key reset, error recovery)
msg = "hello world"
%w[SHA256 sha256 SHA512 sha512 SHA1 sha1 SHA384 sha384 MD5 md5].each do |alg|
  puts "dig:#{alg}=#{OpenSSL::Digest.hexdigest(alg, msg)}"
end

%w[SHA256 sha256 SHA1 sha1 SHA384 sha384 SHA512 sha512].each do |alg|
  h1 = OpenSSL::HMAC.hexdigest(alg, "secret-key", msg)
  h_empty = OpenSSL::HMAC.hexdigest(alg, "", msg)
  h2 = OpenSSL::HMAC.hexdigest(alg, "other-key", msg)
  raise "empty key reused previous key for #{alg}" if h_empty == h1
  puts "hmac:#{alg}=#{h1}:#{h_empty}:#{h2}"
end

# Invalid digest error followed immediately by valid Digest and HMAC calls
begin
  OpenSSL::Digest.hexdigest("NO_SUCH_DIGEST_XYZ", msg)
  puts "dig_err=MISSED"
rescue OpenSSL::Digest::DigestError => e
  puts "dig_err=#{e.class}"
end
puts "dig_after_err=#{OpenSSL::Digest.hexdigest("SHA256", msg)}"

begin
  OpenSSL::HMAC.hexdigest("NO_SUCH_DIGEST_XYZ", "k", msg)
  puts "hmac_err=MISSED"
rescue OpenSSL::Digest::DigestError => e
  puts "hmac_err=#{e.class}"
end
puts "hmac_after_err=#{OpenSSL::HMAC.hexdigest("SHA512", "secret-key", msg)}"

# Exercise native digest and HMAC paths directly when available (repeated
# standard names including SHA1/SHA256, algorithm switches, uncached alias
# "SHA-256", empty-key reset, and invalid-digest recovery) against CRuby values.
if defined?(OpenSSL::Native)
  %w[SHA256 sha256 SHA1 sha1 SHA384 sha384 SHA512 sha512 MD5 md5 SHA-256].each do |alg|
    want = OpenSSL::Digest.digest(alg == "SHA-256" ? "SHA256" : alg, msg)
    d1 = OpenSSL::Native.digest_bytes(alg, msg)
    d2 = OpenSSL::Native.digest_bytes(alg, msg)
    raise "native digest mismatch for #{alg}" unless d1 == want && d2 == want
  end
  raise "native switch 1" unless OpenSSL::Native.digest_bytes("SHA1", msg) == OpenSSL::Digest.digest("SHA1", msg)
  raise "native switch 2" unless OpenSSL::Native.digest_bytes("SHA-256", msg) == OpenSSL::Digest.digest("SHA256", msg)
  raise "native switch 3" unless OpenSSL::Native.digest_bytes("SHA256", msg) == OpenSSL::Digest.digest("SHA256", msg)
  begin
    OpenSSL::Native.digest_bytes("NO_SUCH_DIGEST_XYZ", msg)
    raise "expected DigestError"
  rescue OpenSSL::Digest::DigestError
  end
  raise "native digest after err" unless OpenSSL::Native.digest_bytes("SHA256", msg) == OpenSSL::Digest.digest("SHA256", msg)

  %w[SHA256 sha256 SHA1 sha1 SHA384 sha384 SHA512 sha512 SHA-256].each do |alg|
    canon = alg == "SHA-256" ? "SHA256" : alg
    want1 = OpenSSL::HMAC.digest(canon, "secret-key", msg)
    want_empty = OpenSSL::HMAC.digest(canon, "", msg)
    want2 = OpenSSL::HMAC.digest(canon, "other-key", msg)
    h1 = OpenSSL::Native.hmac_bytes(alg, "secret-key", msg)
    h_empty = OpenSSL::Native.hmac_bytes(alg, "", msg)
    h2 = OpenSSL::Native.hmac_bytes(alg, "other-key", msg)
    h1_again = OpenSSL::Native.hmac_bytes(alg, "secret-key", msg)
    unless h1 == want1 && h_empty == want_empty && h2 == want2 && h1_again == want1
      raise "native hmac mismatch for #{alg}"
    end
  end
  begin
    OpenSSL::Native.hmac_bytes("NO_SUCH_DIGEST_XYZ", "secret-key", msg)
    raise "expected DigestError"
  rescue OpenSSL::Digest::DigestError
  end
  raise "native hmac after err" unless OpenSSL::Native.hmac_bytes("SHA256", "secret-key", msg) == OpenSSL::HMAC.digest("SHA256", "secret-key", msg)
end

# X509::Certificate#sign across standard digests (SHA256/384/512/1/224),
# hyphenated alias (SHA-256), and invalid digest followed immediately by valid SHA256.
ec_sign_key = OpenSSL::PKey::EC.generate("prime256v1")
%w[SHA256 sha256 SHA384 SHA512 SHA1 SHA224 SHA-256].each do |alg|
  c = OpenSSL::X509::Certificate.new
  c.version = 2
  c.serial = 42
  c.subject = OpenSSL::X509::Name.new([["CN", "sign.example"]])
  c.issuer = c.subject
  c.public_key = ec_sign_key
  c.not_before = Time.utc(2026, 1, 1)
  c.not_after = Time.utc(2027, 1, 1)
  c.sign(ec_sign_key, alg)
  puts "x509_sign:#{alg}=#{c.verify(ec_sign_key)}"
end

begin
  c = OpenSSL::X509::Certificate.new
  c.version = 2
  c.serial = 43
  c.subject = OpenSSL::X509::Name.new([["CN", "bad.example"]])
  c.issuer = c.subject
  c.public_key = ec_sign_key
  c.not_before = Time.utc(2026, 1, 1)
  c.not_after = Time.utc(2027, 1, 1)
  c.sign(ec_sign_key, "NO_SUCH_DIGEST_XYZ")
  puts "x509_bad_dig=MISSED"
rescue OpenSSL::Digest::DigestError => e
  puts "x509_bad_dig=#{e.class}"
end

c_ok = OpenSSL::X509::Certificate.new
c_ok.version = 2
c_ok.serial = 44
c_ok.subject = OpenSSL::X509::Name.new([["CN", "recover.example"]])
c_ok.issuer = c_ok.subject
c_ok.public_key = ec_sign_key
c_ok.not_before = Time.utc(2026, 1, 1)
c_ok.not_after = Time.utc(2027, 1, 1)
c_ok.sign(ec_sign_key, "SHA256")
puts "x509_after_err=#{c_ok.verify(ec_sign_key)}"

# 3. AES-128/256-GCM (switching cipher, iv_len, AAD, empty plaintext, tag error recovery)
def gcm_roundtrip(name, key, iv, aad, pt)
  enc = OpenSSL::Cipher.new(name)
  enc.encrypt
  enc.key = key
  enc.iv_len = iv.bytesize
  enc.iv = iv
  enc.auth_data = aad
  ct = (pt.empty? ? "".b : enc.update(pt)) + enc.final
  tag = enc.auth_tag

  dec = OpenSSL::Cipher.new(name)
  dec.decrypt
  dec.key = key
  dec.iv_len = iv.bytesize
  dec.iv = iv
  dec.auth_tag = tag
  dec.auth_data = aad
  got = (ct.empty? ? "".b : dec.update(ct)) + dec.final
  [got == pt, ct, tag]
end

k16 = "0123456789abcdef".b
k24 = "0123456789abcdef01234567".b
k32 = "0123456789abcdef0123456789abcdef".b
iv12 = "123456789012".b
iv16 = "1234567890123456".b

ok1, ct1, tag1 = gcm_roundtrip("aes-128-gcm", k16, iv12, "aad-1", "plaintext-128")
ok2, ct2, tag2 = gcm_roundtrip("aes-256-gcm", k32, iv16, "aad-2", "plaintext-256-iv16")
ok3, _ct3, _tag3 = gcm_roundtrip("aes-256-gcm", k32, iv12, "", "")
ok4, _ct4, _tag4 = gcm_roundtrip("aes-128-gcm", k16, iv16, "", "no-aad-128")
puts "gcm_rt=#{ok1},#{ok2},#{ok3},#{ok4}"

# Consecutive same-cipher / same-iv_len GCM transitions from non-empty AAD to empty AAD
# (for both 12-byte and 16-byte IVs, exercising reused encrypt and decrypt contexts)
[iv12, iv16].each do |iv|
  e1 = OpenSSL::Cipher.new("aes-256-gcm")
  e1.encrypt; e1.key = k32; e1.iv_len = iv.bytesize; e1.iv = iv; e1.auth_data = "aad"
  c_with_aad = e1.update("msg-aad") + e1.final
  t_with_aad = e1.auth_tag

  e2 = OpenSSL::Cipher.new("aes-256-gcm")
  e2.encrypt; e2.key = k32; e2.iv_len = iv.bytesize; e2.iv = iv; e2.auth_data = ""
  c_no_aad = e2.update("msg-empty-aad") + e2.final
  t_no_aad = e2.auth_tag

  d1 = OpenSSL::Cipher.new("aes-256-gcm")
  d1.decrypt; d1.key = k32; d1.iv_len = iv.bytesize; d1.iv = iv; d1.auth_tag = t_with_aad; d1.auth_data = "aad"
  p1 = d1.update(c_with_aad) + d1.final

  d2 = OpenSSL::Cipher.new("aes-256-gcm")
  d2.decrypt; d2.key = k32; d2.iv_len = iv.bytesize; d2.iv = iv; d2.auth_tag = t_no_aad; d2.auth_data = ""
  p2 = d2.update(c_no_aad) + d2.final

  puts "gcm_aad_drop_iv#{iv.bytesize}=#{p1 == "msg-aad"},#{p2 == "msg-empty-aad"}"
end

# Intentional tag mismatch followed immediately by valid decrypt and valid encrypt
bad_tag = tag2.dup
bad_tag.setbyte(0, bad_tag.getbyte(0) ^ 0xff)
begin
  dec = OpenSSL::Cipher.new("aes-256-gcm")
  dec.decrypt
  dec.key = k32
  dec.iv_len = iv16.bytesize
  dec.iv = iv16
  dec.auth_tag = bad_tag
  dec.auth_data = "aad-2"
  dec.update(ct2)
  dec.final
  puts "gcm_bad_tag=MISSED"
rescue OpenSSL::Cipher::CipherError => e
  puts "gcm_bad_tag=#{e.is_a?(OpenSSL::Cipher::CipherError)}"
end

ok_after_bad_dec, _c, _t = gcm_roundtrip("aes-256-gcm", k32, iv16, "aad-2", "after-bad-tag")
ok_after_bad_128, _c, _t = gcm_roundtrip("aes-128-gcm", k16, iv12, "aad-1", "after-bad-tag-128")
puts "gcm_recover=#{ok_after_bad_dec},#{ok_after_bad_128}"

# AES-128/192/256-CTR with multi-chunk non-block-aligned offsets
[["aes-128-ctr", k16], ["aes-192-ctr", k24], ["aes-256-ctr", k32]].each do |name, key|
  e = OpenSSL::Cipher.new(name)
  e.encrypt
  e.key = key
  e.iv = iv16
  c_all = e.update("hello") + e.update(" world, 0123456789!") + e.update(" end") + e.final

  d = OpenSSL::Cipher.new(name)
  d.decrypt
  d.key = key
  d.iv = iv16
  p_all = d.update(c_all.byteslice(0, 7)) + d.update(c_all.byteslice(7, c_all.bytesize - 7)) + d.final
  puts "ctr:#{name}=#{p_all == "hello world, 0123456789! end"}"
end

# 4. EC sign + verify round-trip (P-256, P-384, P-521)
%w[prime256v1 secp384r1 secp521r1].each do |curve|
  k = OpenSSL::PKey::EC.generate(curve)
  dig = OpenSSL::Digest::SHA256.digest("ec-sign-payload-#{curve}")
  sig = k.dsa_sign_asn1(dig)
  good = k.dsa_verify_asn1(dig, sig)
  bad = k.dsa_verify_asn1(OpenSSL::Digest::SHA256.digest("tampered"), sig)
  puts "ec:#{curve}=#{good},#{bad}"
end

# 5. SSLContext with custom X509::Store, default store, and dynamic ENV["SSL_CERT_FILE"]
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

leaf = OpenSSL::X509::Certificate.new(LEAF_PEM)
ca = OpenSSL::X509::Certificate.new(CA_PEM)
server_ctx = OpenSSL::SSL::SSLContext.new
server_ctx.add_certificate(leaf, OpenSSL::PKey.read(KEY_PEM))

def tls_exchange(server_ctx, store)
  server = TCPServer.new("127.0.0.1", 0)
  port = server.addr[1]
  t = Thread.new do
    sock = server.accept
    ssl = OpenSSL::SSL::SSLSocket.new(sock, server_ctx)
    begin
      ssl.accept
      line = ssl.gets
      ssl.write("ok:#{line}")
      ssl.close
    rescue OpenSSL::SSL::SSLError, SystemCallError
      nil
    ensure
      sock.close
    end
  end

  ctx = OpenSSL::SSL::SSLContext.new
  ctx.verify_mode = OpenSSL::SSL::VERIFY_PEER
  ctx.verify_hostname = true
  if store
    ctx.cert_store = store
  else
    ctx.set_params(verify_mode: OpenSSL::SSL::VERIFY_PEER)
  end
  sock = TCPSocket.new("127.0.0.1", port)
  ssl = OpenSSL::SSL::SSLSocket.new(sock, ctx)
  ssl.hostname = "turn.jayang-dong.example"
  res = begin
    ssl.connect
    ssl.write("ping\n")
    got = ssl.gets
    ssl.close
    got
  rescue OpenSSL::SSL::SSLError
    "refused"
  end
  sock.close
  t.join
  server.close
  res
end

custom_store = OpenSSL::X509::Store.new
custom_store.add_cert(ca)
puts "tls_custom=#{tls_exchange(server_ctx, custom_store)}"

# Default store (no SSL_CERT_FILE): refuses self-signed test CA and caches default store
old_cert_file = ENV["SSL_CERT_FILE"]
old_cert_dir = ENV["SSL_CERT_DIR"]
begin
  ENV.delete("SSL_CERT_FILE")
  ENV.delete("SSL_CERT_DIR")
  puts "tls_default_before=#{tls_exchange(server_ctx, nil)}"

  # Dynamic ENV["SSL_CERT_FILE"] trusts CA_PEM both via a fresh Store and via
  # the default-store path (bypassing the cached compiled-in default store).
  Dir.mktmpdir do |dir|
    ca_path = File.join(dir, "ca.pem")
    File.write(ca_path, CA_PEM)
    ENV["SSL_CERT_FILE"] = ca_path
    if defined?(OpenSSL::Native)
      got_default = tls_exchange(server_ctx, nil)
      raise "expected default store to respect SSL_CERT_FILE, got #{got_default.inspect}" unless got_default == "ok:ping\n"
    end
    env_store = OpenSSL::X509::Store.new
    env_store.set_default_paths
    puts "tls_env_store=#{tls_exchange(server_ctx, env_store)}"
  end

  # Removing SSL_CERT_FILE returns to default store (refuses test CA again)
  ENV.delete("SSL_CERT_FILE")
  puts "tls_default_after=#{tls_exchange(server_ctx, nil)}"

  # In-place modification of a hashed CA file inside SSL_CERT_DIR (without
  # changing directory mtime/ctime) must be seen immediately by fresh verifications.
  Dir.mktmpdir do |dir|
    hash_path = File.join(dir, "3f920d4c.0")
    File.write(hash_path, CA_PEM)
    ENV["SSL_CERT_DIR"] = dir

    if defined?(OpenSSL::Native)
      got_dir_default = tls_exchange(server_ctx, nil)
      raise "expected default store to trust SSL_CERT_DIR CA, got #{got_dir_default.inspect}" unless got_dir_default == "ok:ping\n"
    end
    dir_store1 = OpenSSL::X509::Store.new
    dir_store1.set_default_paths
    puts "tls_cert_dir_initial=#{tls_exchange(server_ctx, dir_store1)}"

    # Replace the hashed CA file in-place with an unrelated CA cert.
    other_key = OpenSSL::PKey::EC.generate("prime256v1")
    other_ca = OpenSSL::X509::Certificate.new
    other_ca.version = 2
    other_ca.serial = 99
    other_ca.subject = OpenSSL::X509::Name.new([["CN", "Han River Test CA"]])
    other_ca.issuer = other_ca.subject
    other_ca.public_key = other_key
    other_ca.not_before = Time.utc(2026, 1, 1)
    other_ca.not_after = Time.utc(2030, 1, 1)
    other_ca.sign(other_key, "SHA256")
    File.open(hash_path, "wb") { |f| f.write(other_ca.to_pem) }

    if defined?(OpenSSL::Native)
      got_dir_after = tls_exchange(server_ctx, nil)
      raise "expected default store to reject replaced SSL_CERT_DIR CA, got #{got_dir_after.inspect}" unless got_dir_after == "refused"
    end
    dir_store2 = OpenSSL::X509::Store.new
    dir_store2.set_default_paths
    puts "tls_cert_dir_replaced=#{tls_exchange(server_ctx, dir_store2)}"
  end
  ENV.delete("SSL_CERT_DIR")
ensure
  old_cert_file ? (ENV["SSL_CERT_FILE"] = old_cert_file) : ENV.delete("SSL_CERT_FILE")
  old_cert_dir ? (ENV["SSL_CERT_DIR"] = old_cert_dir) : ENV.delete("SSL_CERT_DIR")
end

# 6. Multi-threaded concurrent stress test across Digest, HMAC, GCM, CTR, BN, EC
expected_sha256 = OpenSSL::Digest.hexdigest("SHA256", "mt-msg")
expected_sha256_bin = OpenSSL::Digest.digest("SHA256", "mt-msg")
expected_sha1_bin = OpenSSL::Digest.digest("SHA1", "mt-msg")
expected_hmac512 = OpenSSL::HMAC.hexdigest("SHA512", "mt-key", "mt-msg")
expected_hmac384_empty = OpenSSL::HMAC.hexdigest("SHA384", "", "mt-msg")
expected_hmac256_bin = OpenSSL::HMAC.digest("SHA256", "mt-key", "mt-msg")
expected_hmac1_bin = OpenSSL::HMAC.digest("SHA1", "mt-key", "mt-msg")
expected_hmac256_empty_bin = OpenSSL::HMAC.digest("SHA256", "", "mt-msg")
mt_ec = OpenSSL::PKey::EC.generate("prime256v1")
mt_dig = OpenSSL::Digest::SHA256.digest("mt-ec")

workers = 4.times.map do |tid|
  Thread.new do
    ok = true
    25.times do |iter|
      ok = false unless OpenSSL::Digest.hexdigest("SHA256", "mt-msg") == expected_sha256
      ok = false unless OpenSSL::HMAC.hexdigest("SHA512", "mt-key", "mt-msg") == expected_hmac512
      ok = false unless OpenSSL::HMAC.hexdigest("SHA384", "", "mt-msg") == expected_hmac384_empty
      if defined?(OpenSSL::Native)
        ok = false unless OpenSSL::Native.digest_bytes("SHA256", "mt-msg") == expected_sha256_bin
        ok = false unless OpenSSL::Native.digest_bytes("SHA1", "mt-msg") == expected_sha1_bin
        ok = false unless OpenSSL::Native.digest_bytes("SHA-256", "mt-msg") == expected_sha256_bin
        ok = false unless OpenSSL::Native.hmac_bytes("SHA256", "mt-key", "mt-msg") == expected_hmac256_bin
        ok = false unless OpenSSL::Native.hmac_bytes("SHA1", "mt-key", "mt-msg") == expected_hmac1_bin
        ok = false unless OpenSSL::Native.hmac_bytes("SHA-256", "mt-key", "mt-msg") == expected_hmac256_bin
        ok = false unless OpenSSL::Native.hmac_bytes("SHA256", "", "mt-msg") == expected_hmac256_empty_bin
      end
      # Trigger invalid digest error mid-loop to verify TLS reset under concurrency
      begin
        OpenSSL::HMAC.hexdigest("BAD_ALG_MT", "k", "m")
        ok = false
      rescue OpenSSL::Digest::DigestError
      end
      ok = false unless OpenSSL::HMAC.hexdigest("SHA512", "mt-key", "mt-msg") == expected_hmac512

      # GCM round-trip + tag mismatch + recovery
      pt = "worker-#{tid}-iter-#{iter}"
      rt_ok, ct, tag = gcm_roundtrip(iter.even? ? "aes-256-gcm" : "aes-128-gcm",
                                     iter.even? ? k32 : k16,
                                     iter.even? ? iv12 : iv16,
                                     "aad-#{tid}", pt)
      ok = false unless rt_ok
      bt = tag.dup
      bt.setbyte(0, bt.getbyte(0) ^ 1)
      begin
        dc = OpenSSL::Cipher.new(iter.even? ? "aes-256-gcm" : "aes-128-gcm")
        dc.decrypt
        dc.key = iter.even? ? k32 : k16
        dc.iv_len = (iter.even? ? iv12 : iv16).bytesize
        dc.iv = iter.even? ? iv12 : iv16
        dc.auth_tag = bt
        dc.auth_data = "aad-#{tid}"
        dc.update(ct)
        dc.final
        ok = false
      rescue OpenSSL::Cipher::CipherError
      end

      # CTR round-trip
      ec = OpenSSL::Cipher.new("aes-256-ctr")
      ec.encrypt; ec.key = k32; ec.iv = iv16
      cc = ec.update(pt) + ec.final
      dc = OpenSSL::Cipher.new("aes-256-ctr")
      dc.decrypt; dc.key = k32; dc.iv = iv16
      ok = false unless (dc.update(cc) + dc.final) == pt

      # BN compare & to_s
      b1 = OpenSSL::BN.new(9223372036854775808 + tid * 100 + iter)
      b2 = OpenSSL::BN.new(tid * 100 + iter)
      ok = false unless (b1 <=> b2) == 1
      ok = false unless (b2 <=> b1) == -1
      ok = false unless b2.to_s(10) == (tid * 100 + iter).to_s

      # EC sign & verify
      if iter < 5
        sig = mt_ec.dsa_sign_asn1(mt_dig)
        ok = false unless mt_ec.dsa_verify_asn1(mt_dig, sig)
      end
    end
    ok
  end
end

puts "mt_all_ok=#{workers.map(&:value).all?}"
