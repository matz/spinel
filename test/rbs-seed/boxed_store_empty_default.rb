# The signature in sig/ types the parameter Hash[String, Integer]. An Integer
# past 64 bits stored through a box into the empty default is kept, as CRuby
# keeps it: the default is built as the general Hash.

class BoxedEmptyDefaultWriter
  def self.fill(attrs = {})
    box = [attrs][0]
    box["big"] = 1 << 100
    attrs["big"]
  end
end

p BoxedEmptyDefaultWriter.fill
