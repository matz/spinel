def show(value)
  p value.chr(Encoding::ASCII)
rescue NoMethodError => e
  p e.name, e.args, e.receiver.equal?(value)
rescue RangeError, ArgumentError => e
  p e.class
end

show(65)
show(128)
show(2**100)
show(:key)
show(false)
show(nil)
show(5.5)
show([1])
show("str")

module Sandbox
  module Encoding
    ASCII = ::Encoding::UTF_8
  end

  def self.run
    p [300, "z"].first.chr(Encoding::ASCII)
  end
end
Sandbox.run

class EncodingName
  def to_str
    p :converted
    "UTF-8"
  end
end

module Nested
  module Encoding
    UTF_8 = EncodingName.new
    ASCII = "internal"
  end

  def self.run
    p [300, "z"].first.chr(Encoding::UTF_8)
    p [65, "z"].first.chr(Encoding::ASCII).encoding
  end
end
Nested.run
