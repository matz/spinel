# A program that makes a TLS context links the package's libssl half and
# libssl.
require "openssl"
ctx = OpenSSL::SSL::SSLContext.new
p ctx.ciphers.empty?
p ctx.options.is_a?(Integer)
