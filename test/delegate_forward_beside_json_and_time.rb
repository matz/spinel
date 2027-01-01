# A call of a name the program only spells for a Time, on a receiver that may be a SimpleDelegator: its method_missing
# sends the name on with *args and **kw, and that arm was added again each round of the inference, up to the cap.
require "bigdecimal"
class BigDecimal
  alias_method :plain_to_s, :to_s
  def to_s(format = "F") = plain_to_s(format)
end
require "delegate"
require "time"
require "json"
def encode(value)
  case value
  when Hash then value.to_h { |k, v| [k.to_s, encode(v)] }
  when Time then value.iso8601(3)
  when BigDecimal then value.to_s
  else value
  end
end
p Date.new(2001, 2, 3).next.to_s
p encode({ a: Time.at(0).utc, b: BigDecimal("1.5"), c: [1] })
p SimpleDelegator.new(Time.at(0).utc).iso8601(3)
