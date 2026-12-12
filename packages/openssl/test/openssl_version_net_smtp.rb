require "openssl"
require "net/smtp"

p defined?(OpenSSL::VERSION)
p OpenSSL::VERSION.is_a?(String)
smtp = Net::SMTP.new("127.0.0.1", 25)
smtp.enable_starttls_auto
p smtp.starttls_auto?
p smtp.starttls_always?
smtp.disable_starttls
smtp.enable_tls
p smtp.tls?
