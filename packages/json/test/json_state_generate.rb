# JSON::State and generate/pretty_generate with options walk the value in
# Ruby (json.rb): layout as json's C generator writes it, a program's own
# to_json(*a) nesting at the State's depth, nesting and NaN errors.
require "json"
class Pt
  def initialize(x, y)
    @x = x
    @y = y
  end
  def to_json(*a) = { "x" => @x, "y" => @y }.to_json(*a)
end
class Plain
  def to_s = "plain"
end
doc = { "a" => [1, 2.5, nil, true, "é\"q/"], :b => Pt.new(1, [2]), "c" => Plain.new, 3 => {} , "e" => []}
puts JSON.generate(doc)
puts JSON.generate(doc, ascii_only: true)
puts JSON.pretty_generate(doc)
puts JSON.pretty_generate(doc, indent: "\t", space_before: " ")
puts JSON::State.new(indent: "  ", object_nl: "\n").generate(doc)
puts JSON.generate([1.0/0], allow_nan: true)
begin
  JSON.generate([[[1]]], max_nesting: 2)
rescue JSON::NestingError => e
  puts e.message
end
begin
  JSON.generate([0.0/0], indent: "")
rescue JSON::GeneratorError => e
  puts e.message
end
s = JSON::State.new(indent: "  ")
p s.indent, s.to_h[:indent], s.allow_nan?
