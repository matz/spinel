require "openssl"

puts OpenSSL::X509::DEFAULT_CERT_FILE_ENV, OpenSSL::X509::DEFAULT_CERT_DIR_ENV
defaults = [
  OpenSSL::X509::DEFAULT_CERT_AREA,
  OpenSSL::X509::DEFAULT_CERT_DIR,
  OpenSSL::X509::DEFAULT_CERT_FILE,
  OpenSSL::X509::DEFAULT_PRIVATE_DIR,
  OpenSSL::X509::DEFAULT_CERT_FILE_ENV,
  OpenSSL::X509::DEFAULT_CERT_DIR_ENV,
]
p defaults.all? { |path| !path.empty? && path.frozen? && path.encoding == Encoding::BINARY }
