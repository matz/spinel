# JSON::Coder (strict, with an as_json block), JSON.load / unsafe_load
# (blank sources, NaN, create_additions, a proc), JSON[] and Kernel#JSON.
require "json"
class Pt
  def initialize(x) = @x = x
  def self.json_create(h) = new(h["x"])
  attr_reader :x
end
c = JSON::Coder.new { |o, is_key| o.is_a?(Pt) ? { "pt" => o.x } : o.to_s }
puts c.dump([1, Pt.new(2), { 3 => Pt.new(4) }])
p c.load('{"a":[1,2]}')
begin
  JSON::Coder.new.dump([Pt.new(1)])
rescue JSON::GeneratorError => e
  puts e.message
end
p JSON.load('{"json_class":"Pt","x":7}').x
p JSON.load("")
p JSON.load("[NaN]").first.nan?
p JSON.unsafe_load('{"json_class":"Pt","x":8}').x
p JSON('[1]')
p JSON([1, 2])
p JSON['{"k":true}']
p JSON.load('[1,2]', ->(v) { v.is_a?(Integer) ? v + 1 : v })
