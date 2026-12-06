# A program's `module Holder::HMAC`, Holder a constant holding a value the
# compiler does not follow, is no reopening of OpenSSL::HMAC.
require "openssl"
module Widget; end
Holder = [Widget].first
module Holder::HMAC
  def self.label = "widget hmac"
end
p Holder::HMAC.label
p OpenSSL::HMAC.hexdigest("SHA256", "key", "data")
