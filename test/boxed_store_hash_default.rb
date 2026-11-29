# The integer store runs on Sink. Both receivers flow through the same local,
# so analysis also considers the empty Hash default for that store.

class Sink
  def []=(key, value)
    value
  end
end

class Writer
  #: (?Hash[Symbol, untyped]) -> untyped
  def self.fill(attrs = {})
    target = Sink.new
    target[1] = "ignored"
    target = attrs
    target[:count] = 2
    attrs[:count]
  end
end

p Writer.fill
