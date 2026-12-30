# a boxed X509::Store has no copy, as in CRuby
require "openssl"
store = [OpenSSL::X509::Store.new, 1][0]
begin
  store.dup
rescue NoMethodError => e
  puts e.message
end
begin
  store.clone
rescue NoMethodError => e
  puts e.message
end
GC.start
