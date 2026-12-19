require "openssl"
require "base64"

# A certificate with five extensions (the leaf of acme-client's
# spec/fixtures/certificate_chain.pem).
PEM = <<~CERT
-----BEGIN CERTIFICATE-----
MIICYjCCAgmgAwIBAgIIKa/WIASdB6QwCgYIKoZIzj0EAwIwKDEmMCQGA1UEAxMd
UGViYmxlIEludGVybWVkaWF0ZSBDQSAxZGQzZTEwHhcNMjYwMzA1MTkzMjQzWhcN
MjYwNjAzMTkzMjQyWjAAMIIBIjANBgkqhkiG9w0BAQEFAAOCAQ8AMIIBCgKCAQEA
uYSAStYbZeVp/lIoqa53Mjrh69BOLcA1txmvsKdMZsrj3A6HCI7wgCNGaA70PAFJ
JzH+fI7fJGlF2UEYILjY21l2nmlmhOhDmRc5ltZwKHSp0sXYLjJpeAle88TIVMsM
SktOxXxtg0qhHj8I8srW0pM6xWcNm82TTMTCUG0BH65r85jKDXad9PCwRUVoLzQC
SqZT6gNCLLyw1+RtmKzfnuveE8C433m7Asb66opbsBKW92oNnMtxGByxH8l0z5WZ
NJCkJpPL8i1nxj05VCPqffuEPpaqb2Xp9ZRpzE2T5k6hWF/m6xeZAB0FHd2zW+ln
R99oA+0WrP5qcoP2BrwiYwIDAQABo3oweDAOBgNVHQ8BAf8EBAMCB4AwEwYDVR0l
BAwwCgYIKwYBBQUHAwEwDAYDVR0TAQH/BAIwADAfBgNVHSMEGDAWgBT2BzAKmJmU
cSNP2Nj+kSXns1DE6jAiBgNVHREBAf8EGDAWghRhcmktdGVzdC5leGFtcGxlLmNv
bTAKBggqhkjOPQQDAgNHADBEAiAkgBl2+ZuCh2XyKWdRmapgMoe2yPzvR8D6pxFG
adNhawIgTyRwgNJx0nO9GE0t/Ao7jYoiFIVkMov8oMpsKQ+UafU=
-----END CERTIFICATE-----
CERT

cert = OpenSSL::X509::Certificate.new(PEM)
exts = cert.extensions
p exts.size, exts.map(&:class).uniq
# libcrypto before 3.2 prints the key identifier behind "keyid:" and a
# newline after it, so that value is compared without them.
def printed(ext) = ext.value.sub(/\Akeyid:/, "").chomp

exts.each do |ext|
  p [ext.oid, printed(ext), ext.critical?, ext.to_der.bytesize]
  p ext.to_a == [ext.oid, ext.value, ext.critical?]
  p ext.to_h == { "oid" => ext.oid, "value" => ext.value, "critical" => ext.critical? }
  p ext.to_s == "#{ext.oid} = #{ext.critical? ? "critical, " : ""}#{ext.value.gsub("\n", ", ")}"
  p [ext.oid.encoding, ext.value.encoding, ext.to_der.encoding, ext.to_s.encoding]
end
p exts[0].to_a, exts[0].to_h, exts[0].to_s, exts[1].to_s
aki = exts.find { |ext| ext.oid == "authorityKeyIdentifier" }
p aki.value_der, aki.to_der.unpack1("H*")
p aki == cert.extensions[3], aki == exts[0], aki == 1, aki.equal?(cert.extensions[3])
p OpenSSL::X509::Extension.new(aki.to_der).to_a == aki.to_a
p cert.extensions.frozen?, OpenSSL::X509::Certificate.new.extensions
begin
  OpenSSL::X509::Extension.new("junk")
rescue OpenSSL::X509::ExtensionError => e
  p e.class
end

# RFC 9773's certificate identifier, as acme-client's
# Util.ari_certificate_identifier computes it.
aki_value = aki.value
hex_string = if aki_value =~ /keyid:([0-9A-Fa-f:]+)/
  $1
elsif aki_value =~ /^[0-9A-Fa-f:]+$/
  aki_value
else
  raise ArgumentError, "Could not parse Authority Key Identifier"
end
key_identifier = hex_string.split(":").map { |hex| hex.to_i(16).chr }.join
serial_der = OpenSSL::ASN1::Integer.new(cert.serial).to_der
header_length = 0
OpenSSL::ASN1.traverse(serial_der) { |_depth, _offset, header_len| header_length = header_len }
serial_value = serial_der.byteslice(header_length..-1)
puts "#{Base64.urlsafe_encode64(key_identifier, padding: false)}.#{Base64.urlsafe_encode64(serial_value, padding: false)}"

# A value of more than one line (authorityInfoAccess, crlDistributionPoints):
# to_s joins the lines with ", ".
MULTI = <<~CERT
-----BEGIN CERTIFICATE-----
MIIB4zCCAYmgAwIBAgICEjQwCgYIKoZIzj0EAwIwHTEbMBkGA1UEAwwSbXVsdGkt
bGluZS5leGFtcGxlMB4XDTI2MDEwMTAwMDAwMFoXDTM2MDEwMTAwMDAwMFowHTEb
MBkGA1UEAwwSbXVsdGktbGluZS5leGFtcGxlMFkwEwYHKoZIzj0CAQYIKoZIzj0D
AQcDQgAETe5PRrfaQ6bNOyDHp4reVlKcZkna5tZZbuO8hKAbhV2bMvgBhk4F4dmF
pt3FKaWIKLBioOBluSpkBv7JxcdTMKOBuDCBtTAMBgNVHRMBAf8EAjAAMFoGCCsG
AQUFBwEBBE4wTDAoBggrBgEFBQcwAoYcaHR0cDovL2NhLmV4YW1wbGUvaXNzdWVy
LmNydDAgBggrBgEFBQcwAYYUaHR0cDovL29jc3AuZXhhbXBsZS8wSQYDVR0fBEIw
QDAeoBygGoYYaHR0cDovL2NybC5leGFtcGxlL2EuY3JsMB6gHKAahhhodHRwOi8v
Y3JsLmV4YW1wbGUvYi5jcmwwCgYIKoZIzj0EAwIDSAAwRQIgQt3k3oLl7b6Guuf9
opC6s35D8/RFsUYbem+ZogbtKHICIQDaVNex3sKvalrumpHy01T6FDVF2sHoqom1
VvGUA3YkFg==
-----END CERTIFICATE-----
CERT
# libcrypto builds differ in the newlines around these values (LibreSSL ends
# authorityInfoAccess with one), so the lines are compared, and to_s against
# the value it is made from.
OpenSSL::X509::Certificate.new(MULTI).extensions.each do |ext|
  p ext.oid, ext.value.split("\n").map(&:strip).reject(&:empty?)
  p ext.to_s == "#{ext.oid} = #{ext.critical? ? "critical, " : ""}#{ext.value.gsub("\n", ", ")}"
  p ext.to_s.include?("\n"), ext.to_a == [ext.oid, ext.value, ext.critical?]
end
multi = OpenSSL::X509::Certificate.new(MULTI).extensions
p multi[1].to_s.start_with?("authorityInfoAccess = CA Issuers - URI:http://ca.example/issuer.crt, OCSP - URI:http://ocsp.example/")

# new copies an Extension (or any object responding to to_der), and the DER
# it keeps is the extension encoded again (bytes after the extension are not
# kept). Explicit critical FALSE is checked via critical?/to_a only, since
# OpenSSL 3.0 and 3.2+ differ on whether i2d_X509_EXTENSION strips it.
bc = OpenSSL::X509::Extension.new(["30090603551d1304023000"].pack("H*"))
explicit = OpenSSL::X509::Extension.new(["300c0603551d1301010004023000"].pack("H*"))
p explicit.critical?, explicit.to_a
p OpenSSL::X509::Extension.new(bc.to_der + "zz").to_der.unpack1("H*")
copy = OpenSSL::X509::Extension.new(bc)
p copy == bc, copy.equal?(bc), copy.to_a

class ExtDerWrapper
  def initialize(der) = @der = der
  def to_der = @der
end
wrapped = OpenSSL::X509::Extension.new(ExtDerWrapper.new(bc.to_der))
p wrapped == bc, wrapped.to_a

# Unknown OID (i2a_ASN1_OBJECT + ASN1_STRING_print fallback), including a
# legitimate empty value.
unk = OpenSSL::X509::Extension.new(["300c06032a0304040568656c6c6f"].pack("H*"))
p unk.oid, unk.value, unk.critical?
unk_empty = OpenSSL::X509::Extension.new(["300706032a03040400"].pack("H*"))
p unk_empty.oid, unk_empty.value, unk_empty.critical?

[1, nil, OpenSSL::ASN1::Integer.new(1).to_der].each do |arg|
  begin
    OpenSSL::X509::Extension.new(arg)
  rescue TypeError, OpenSSL::X509::ExtensionError => e
    p e.class
  end
end
