# OPENSSL_VERSION and OPENSSL_VERSION_NUMBER, the versions a program tests for a feature of libcrypto.
require "openssl"

p OpenSSL::OPENSSL_VERSION.match?(/\A(OpenSSL|LibreSSL) \d+\.\d+\.\d+/)
p OpenSSL::OPENSSL_VERSION.encoding, OpenSSL::OPENSSL_VERSION.frozen?
p OpenSSL::OPENSSL_VERSION_NUMBER >= 0x10100000
