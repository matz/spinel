# spinel: not-cruby -- ffi_func and offload: are Spinel's own
# JSON::State reads its as_json option with to_proc, on a value a program's
# own [] may answer. Bag#[] answers Strings, which Label holds; the Symbol
# Step.new takes is no argument of Label's initialize, nor is Struct.new's.
# Taken as one, to_proc became a send of any method the program names,
# SSLContext#alpn_select_cb= and its ffi_callback among them, and offload:
# true was refused.
require "json"
require "openssl"

module OpenSSLJsonOffload
  ffi_source <<~C
    int offload_triple(int n) { return n * 3; }
  C
  ffi_func :offload_triple, [:int], :int, offload: true
end

class Label
  def initialize(text)
    @text = text
  end

  def to_s = @text
end

class Bag
  def initialize
    @data = {}
  end

  def [](key) = @data[key]

  def []=(key, value)
    @data[key] = value.to_s
  end
end

class Step
  attr_reader :kind

  def initialize(kind)
    @kind = kind
  end

  def self.made(kind) = new(kind)

  def self.start = new(:start)
end

Pair = Struct.new(:left, :right)

bag = Bag.new
bag["x"] = Label.new("one")
p bag["x"]
p Step.new(:create).kind
p Step.made(:destroy).kind
p Step.start.kind
p Pair.new(1, 2).right
p OpenSSL::SSL::SSLContext.new.alpn_protocols.nil?
p JSON::State.new({ indent: "  " }).indent
p OpenSSLJsonOffload.offload_triple(14)
