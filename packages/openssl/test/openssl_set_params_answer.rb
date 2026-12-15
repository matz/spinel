# SSLContext#set_params answers the defaults merged with its params, without
# :options, as CRuby's does, and leaves the Hash it was given as it was.
require 'openssl'
ctx = OpenSSL::SSL::SSLContext.new
r = ctx.set_params(verify_mode: OpenSSL::SSL::VERIFY_NONE)
p r.class, r[:verify_mode], r
p ctx.verify_mode
c2 = OpenSSL::SSL::SSLContext.new
r2 = c2.set_params
p r2, c2.verify_mode
p c2.set_params({})
p c2.set_params(verify_hostname: false, min_version: :TLS1_2, verify_mode: 0)
p c2.set_params(min_version: nil, max_version: OpenSSL::SSL::TLS1_3_VERSION).keys
p c2.set_params(options: 0, verify_mode: 1)
h = { verify_mode: 0 }
c2.set_params(h)
p h
