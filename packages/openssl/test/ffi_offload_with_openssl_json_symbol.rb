# spinel: not-cruby -- ffi_func and offload: are Spinel's own
# JSON::State reads its as_json option with to_proc, on a value a program's
# own [] may answer. Picker#[] answers a Symbol, so the value may be one, but
# only one of the program's Symbol literals: to_proc's send takes those names,
# not every method the program has. As a send of any method it reached
# SSLContext#alpn_select_cb= and its ffi_callback, and offload: true was
# refused.
require "json"
require "openssl"

module OpenSSLJsonSymbolOffload
  ffi_source <<~C
    int offload_double(int n) { return n * 2; }
  C
  ffi_func :offload_double, [:int], :int, offload: true
end

class Picker
  def [](key) = key == "up" ? :upcase : :downcase
end

class Tag
  def initialize(name)
    @name = name
  end

  def label(_key = false) = "tag:#{@name}"
end

pick = Picker.new
p %w[Ab Cd].map(&pick["up"])
p %w[Ab Cd].map(&pick["down"])
p JSON::State.new({ strict: true, as_json: :label }).generate([Tag.new("a"), 1])
p JSON.generate({ "t" => Tag.new("b") }, { strict: true, as_json: ->(obj, _key) { obj.label } })
p OpenSSL::SSL::SSLContext.new.alpn_protocols.nil?
p OpenSSLJsonSymbolOffload.offload_double(21)
