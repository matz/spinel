# spinel: not-cruby -- Encrypted RSA PEM export raises NotImplementedError in the bundled openssl package.
require "openssl"

key = OpenSSL::PKey::RSA.new(1024)
cipher = OpenSSL::Cipher.new("aes-128-cbc")

[
  -> { key.to_s(cipher, "secret") },
  -> { key.to_s(cipher) },
  -> { key.to_s(nil, "secret") },
  -> { key.export(cipher, "secret") },
  -> { key.to_pem(cipher, "secret") },
].each do |fn|
  begin
    fn.call
    puts "unexpected"
  rescue NotImplementedError => e
    puts "#{e.class}: #{e.message}"
  end
end
