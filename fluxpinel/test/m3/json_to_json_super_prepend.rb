# A module prepended to the core classes whose #to_json calls super with a
# JSON::State, as ActiveSupport does, and a Hash subclass like
# HashWithIndifferentAccess whose #to_json calls super(state).
require "json"
module Enc
  def to_json(options = nil)
    if options.is_a?(::JSON::State)
      super(options)
    else
      "enc:" + JSON.generate(self)
    end
  end
end
[Hash, Array, String, Integer, Float, NilClass, TrueClass, FalseClass].each { |k| k.prepend(Enc) }
class HWIA < Hash
  def to_json(state = nil, *) = super(state)
end
class Tags < Array; end
class Name < String
  def to_json(*a) = super
end
h = HWIA.new
h["a"] = { "n" => nil, "t" => true, "f" => 1.5, "s" => "é\u2028</" }
h["b"] = Tags.new([1, Name.new("x"), [2, { "z" => false }]])
puts JSON.generate(h)
puts JSON.generate({ "k" => [h] })
puts h.to_json
puts [1, "a"].to_json
puts "s".to_json
puts 1.to_json
puts nil.to_json
puts JSON.pretty_generate(h)
puts JSON.generate(h, script_safe: true, ascii_only: true)
puts JSON.generate(h, space: " ", object_nl: "\n", indent: "\t")
st = JSON::State.new(indent: "  ", array_nl: "\n")
puts h.to_json(st)
p st.depth
puts h["b"].to_json(st)
puts Name.new("q\"z").to_json(st)
puts JSON.dump(h)
deep = HWIA.new
deep["x"] = [[[[HWIA.new]]]]
begin
  JSON.generate(deep, max_nesting: 3)
rescue JSON::NestingError => e
  puts e.class, e.message
end
puts JSON.generate(deep, max_nesting: 6)
begin
  JSON.generate(HWIA.new.merge("x" => Float::NAN))
rescue JSON::GeneratorError => e
  puts e.class
end
puts JSON.generate(HWIA.new)
puts JSON.generate(Tags.new)
