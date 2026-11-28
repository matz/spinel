# Under --int-overflow=promote, a sum past 64 bits stored through a box into
# an empty Hash default typed Hash[String, Integer] is kept, as CRuby keeps
# it: the default is built as the general Hash.

class PromoteSink
  def []=(key, value)
    value
  end
end

class PromoteWriter
  #: (?Hash[String, Integer]) -> untyped
  def self.fill(attrs = {})
    x = (1 << 62) + (1 << 62)
    target = PromoteSink.new
    target = attrs
    target["big"] = x
    attrs["big"]
  end
end

p PromoteWriter.fill
