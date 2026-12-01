# A JSON::Coder's block answers for NaN and Infinity (json's
# generate_json_float); a block that hands the value back is refused, and
# allow_nan writes the value without asking the block.
require "json"

coder = JSON::Coder.new { |o| o.inspect }
p coder.dump(Float::NAN)
p coder.dump([1.0 / 0, -1.0 / 0, 1.5])
p coder.load(coder.dump(Float::INFINITY))
p JSON::Coder.new { |o| o.nan? ? nil : o.to_s }.dump({ "x" => Float::NAN, "y" => -Float::INFINITY })
begin
  JSON::Coder.new { |o| o.itself }.dump(Float::NAN)
rescue JSON::GeneratorError => e
  p e.message
end
begin
  JSON::Coder.new.dump(Float::NAN)
rescue JSON::GeneratorError => e
  p e.message
end
p JSON::Coder.new(allow_nan: true) { |o| "unused" }.dump([Float::NAN])
begin
  JSON.generate(Float::INFINITY)
rescue JSON::GeneratorError => e
  p e.message
end
# a different non-finite answer goes to the block in turn
p JSON::Coder.new { |o| o.is_a?(Float) && o.nan? ? Float::INFINITY : nil }.dump([Float::NAN])
p JSON::Coder.new { |o| o.is_a?(Float) && o.nan? ? 1.0 / 0 : "inf" }.dump(Float::NAN)
begin
  JSON::Coder.new { |o| o.itself }.dump(-Float::INFINITY)
rescue JSON::GeneratorError => e
  p e.message
end
# a Fragment is an answer the block may give
class Obj; end
p JSON::Coder.new { |o| JSON::Fragment.new("[1]") }.dump([Obj.new])
p JSON::Coder.new { |o| JSON::Fragment.new("7") }.dump(Float::NAN)
