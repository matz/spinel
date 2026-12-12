# spinel: not-cruby -- ffi_func and offload: are Spinel's own
# Requiring "openssl" without calling SSLContext#alpn_select_cb= does not
# activate an ffi_callback, so ffi_func offload: true stays allowed.
require "openssl"

module OpenSSLOffloadGate
  ffi_source <<~C
    #include <time.h>
    static volatile int ssl_gate_open;
    int ssl_gate_wait(int n) {
      struct timespec ts = { 0, 1000000L };
      while (!__atomic_load_n(&ssl_gate_open, __ATOMIC_ACQUIRE)) nanosleep(&ts, NULL);
      return n * 3;
    }
    void ssl_gate_set(void) { __atomic_store_n(&ssl_gate_open, 1, __ATOMIC_RELEASE); }
  C
  ffi_func :ssl_gate_wait, [:int], :int, offload: true
  ffi_func :ssl_gate_set, [], :void
end

p OpenSSL::Digest::SHA256.hexdigest("spinel")
ctx = OpenSSL::SSL::SSLContext.new
p ctx.alpn_protocols.nil?
waiter = Thread.new { OpenSSLOffloadGate.ssl_gate_wait(14) }
opener = Thread.new { sleep 0.05; OpenSSLOffloadGate.ssl_gate_set; :opened }
p opener.value
p waiter.value
