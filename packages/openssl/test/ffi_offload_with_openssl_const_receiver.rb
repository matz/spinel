# spinel: not-cruby -- ffi_func and offload: are Spinel's own
# JSON::State#configure(opts) reads opts[:as_json] with to_proc, and which
# Symbols opts may hold is read off the calls of `configure`. Views.configure
# is called on a module a constant names, so it never runs an instance method
# of JSON::State, but it was counted as one of State#configure's calls: its
# argument, an attr_accessor's reader, made the value a Symbol made at run
# time, to_proc's send reached SSLContext#alpn_select_cb= and its
# ffi_callback, and offload: true was refused.
require "json"
require "openssl"

module OpenSSLConstReceiverOffload
  ffi_source <<~C
    int offload_double(int n) { return n * 2; }
  C
  ffi_func :offload_double, [:int], :int, offload: true
end

class Settings
  attr_accessor :root

  def initialize
    @root = "views"
  end
end

module Views
  def self.configure(root)
    @root = root
  end

  def self.root = @root
end

settings = Settings.new
Views.configure(settings.root)
p Views.root
p JSON::State.new({ strict: true }).generate([1, "a"])
p OpenSSL::SSL::SSLContext.new.alpn_protocols.nil?
p OpenSSLConstReceiverOffload.offload_double(21)
