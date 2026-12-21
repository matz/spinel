# spinel: not-cruby -- ffi_func and offload: are Spinel's own
# SSLContext#set_params reaches servername_cb=, which registers the SNI
# ffi_callback, so any program calling set_params (Net::SMTP over TLS does)
# had an active callback and its own `offload: true` was refused. OpenSSL's
# callbacks are called back only inside its own handshake calls, none of
# them offloaded: declared package_only, they leave a program's offload
# alone, set or not.
require "openssl"

module OpenSSLSetParamsOffload
  ffi_source <<~C
    int offload_double(int n) { return n * 2; }
  C
  ffi_func :offload_double, [:int], :int, offload: true
end

ctx = OpenSSL::SSL::SSLContext.new
p ctx.set_params(verify_mode: OpenSSL::SSL::VERIFY_NONE).key?(:verify_mode)
p ctx.servername_cb.nil?
server = OpenSSL::SSL::SSLContext.new
server.servername_cb = ->(_args) { nil }
server.alpn_select_cb = ->(protos) { protos.first }
p server.servername_cb.nil?
p OpenSSLSetParamsOffload.offload_double(21)
