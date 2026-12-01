# A program #to_json whose answer the compiler cannot type as a String (an
# ivar a variable class's `new` widened, a Struct field): the generator
# still calls it, and an answer that is no String is json's TypeError.
require "json"

class C
  def initialize(j)
    @j = j
  end

  def to_json(*a)
    @j
  end
end
S = Struct.new(:json) do
  def to_json(*) = json
end

puts JSON.generate([C.new("2")])
puts JSON.generate({ "k" => C.new("3") })
puts JSON.pretty_generate([C.new("[1]")])
puts JSON.dump([C.new("4")])
puts JSON.generate([S.new("6")])
begin
  JSON.generate([C.new(5)])
rescue TypeError => e
  p e.message
end
