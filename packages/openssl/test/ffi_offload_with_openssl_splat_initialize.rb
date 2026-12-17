# spinel: not-cruby -- ffi_func and offload: are Spinel's own
# A splat call of one class's initialize (`s.__send__(:initialize, *args)`)
# passes nothing to another class's initialize. It must not make that
# initialize's parameter, and so `&@block` built from it, a Symbol made at
# run time: the public_send arms of that split reached every one-argument
# method, JSON::State#configure among them, and through json's as_json
# to_proc SSLContext#alpn_select_cb=, which activated OpenSSL's ALPN
# ffi_callback and refused the offload: true ffi_func below.
require "json"
require "openssl"

module SplatInitGate
  ffi_source "int splat_init_twice(int n) { return n * 2; }"
  ffi_func :splat_init_twice, [:int], :int, offload: true
end

class SplatStamp
  def self.make(*args)
    s = allocate
    s.__send__(:initialize, *args)
    s
  end

  def initialize(n = 0, m = 1)
    @n = n + m
  end

  attr_reader :n
end

class SplatAdapter
  def initialize(block)
    @block = block
  end

  def <<(str)
    call_block(str, &@block)
  end

  def call_block(str)
    yield str
  end
end

p SplatStamp.make(1).n
a = SplatAdapter.new(proc { |s| puts s })
SplatAdapter.new(nil)
a << "hi"
p SplatInitGate.splat_init_twice(21)
puts JSON.generate([1])
