# decimal_class: each float of the document converted from its text, as
# json's parser does (try_convert, else new); a JSON string that reads like
# a number stays a String. BigDecimal is the same path (Kernel#BigDecimal).
require "json"
p JSON.parse('[1.25]', decimal_class: Float)
class Dec
  def self.try_convert(s) = "dec(#{s})"
end
class Dec2
  def initialize(s) = @s = s
  def inspect = "Dec2<#{@s}>"
end
p JSON.parse('[1.5, "1.5", {"x": 2.0e1}, 3]', decimal_class: Dec)
p JSON.parse('{"a":[-0.5]}', decimal_class: Dec2)
p JSON.parse('{"a":[-0.5]}', decimal_class: Dec, symbolize_names: true)
