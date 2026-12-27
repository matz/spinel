# JSON's older names, its Float constants, create_id=, the options that dump
# and load start from, and Kernel#j / #jj.
require "json"

p JSON.restore("[1]"), JSON.unparse([1, nil]), JSON.fast_unparse({ a: 1 }), JSON.pretty_unparse([1])
p JSON.restore("[NaN]")[0].nan?, JSON.restore("{\"a\":[1]}", ->(v) { v }), JSON.unparse([1], indent: "  ", array_nl: "\n")
p JSON::NaN.nan?, JSON::Infinity, JSON::MinusInfinity

p JSON.create_id
JSON.create_id = "kind"
p JSON.create_id, JSON.create_id.frozen?

class Point
  attr_reader :x

  def initialize(x) = @x = x
  def self.json_create(h) = new(h["x"])
end

p JSON.parse('{"kind":"Point","x":3}', create_additions: true).x
p JSON.parse('{"json_class":"Point","x":3}', create_additions: true)
JSON.create_id = "json_class"
p JSON.parse('{"json_class":"Point","x":4}', create_additions: true).x

p JSON.dump_default_options, JSON.dump([1, 0.0 / 0]), JSON.dump([[1]], 2)
JSON.dump_default_options = { allow_nan: false, indent: " ", array_nl: "\n" }
p JSON.dump([1]), JSON.dump_default_options
begin
  JSON.dump([1.0 / 0])
rescue JSON::GeneratorError => e
  puts e.message
end
JSON.dump_default_options = { max_nesting: false, allow_nan: true }
JSON.dump_default_options[:space] = " "
p JSON.dump({ "a" => [1] })

p JSON.load_default_options, JSON.unsafe_load_default_options
JSON.load_default_options = { symbolize_names: true, allow_blank: true, create_additions: false }
p JSON.load("{\"a\":1}"), JSON.load("")
JSON.unsafe_load_default_options[:symbolize_names] = false
p JSON.unsafe_load("{\"a\":1}"), JSON.unsafe_load_default_options.size

p j([1, 0.0 / 0]), j(1, "a"), j
p jj({ a: [1] })

include JSON
p unparse([2]), pretty_unparse([]), fast_unparse(nil)
