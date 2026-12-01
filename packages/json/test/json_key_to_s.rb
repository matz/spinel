# A key that is no String or Symbol is its #to_s, which must answer a
# String: anything else is the TypeError json_object_i raises (through
# rb_convert_type), in the C walk and the State walk alike.
require "json"

class FakeString
  def to_s = Object.new
end
class Named
  def to_s = "named!"
end

puts JSON.generate(Named.new => 1)
puts JSON.generate({ Named.new => 1 }, indent: " ")
begin
  JSON.generate(FakeString.new => 1)
rescue TypeError => e
  p e.message
end
begin
  JSON.generate({ FakeString.new => 1 }, space: " ")
rescue TypeError => e
  p e.message
end
puts JSON.generate({ 1 => 2, nil => 3, 1.5 => 4, true => 5 })
