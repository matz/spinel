# A store through a box puts a key or value into an empty Hash default that
# the signature's form cannot hold: an Integer past 64 bits, or a key of
# another class. The default is built as the general Hash then, as a
# non-empty default is.

class WidenSink
  def []=(key, value)
    value
  end

  def merge!(other)
    other
  end
end

class WidenWriter
  #: (?Hash[String, Integer]) -> untyped
  def self.big_value(attrs = {})
    box = [attrs][0]
    box["big"] = 1 << 100
    attrs["big"]
  end

  #: (?Hash[Integer, String]) -> untyped
  def self.big_key(attrs = {})
    target = WidenSink.new
    target = attrs
    target[1 << 100] = "ok"
    attrs[1 << 100]
  end

  #: (?Hash[String, Integer]) -> untyped
  def self.big_merge(attrs = {})
    target = WidenSink.new
    target = attrs
    target.merge!({ "big" => 1 << 100 })
    attrs["big"]
  end

  #: (?Hash[Symbol, untyped]) -> untyped
  def self.other_key(attrs = {})
    target = WidenSink.new
    target = attrs
    target[1] = "hello"
    target[:count] = 2
    [attrs[1], attrs[:count]]
  end

  #: (?Hash[Symbol, untyped]) -> untyped
  def self.copied(attrs = {}.clone)
    target = WidenSink.new
    target[1] = "ignored"
    target = attrs
    target[:count] = 2
    attrs[:count]
  end
end

p WidenWriter.big_value
p WidenWriter.big_key
p WidenWriter.big_merge
p WidenWriter.other_key
p WidenWriter.copied
