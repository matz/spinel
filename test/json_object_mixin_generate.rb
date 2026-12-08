# json writes a Hash, an Array and a String itself, ahead of a to_json a
# module mixed into Object defines, in generate and pretty_generate.
require "json"
module M; def to_json(options = nil) = options.is_a?(::JSON::State) ? super(options) : "ENC"; end
Object.prepend(M)
class Pt; def initialize; @x = 1; end; end
p JSON.pretty_generate({ "a" => 1 })
p JSON.pretty_generate([1, { "b" => [2] }])
p JSON.generate({ "a" => 1 })
p JSON.pretty_generate({ "a" => Pt.new }).sub(/0x\h+/, "XX")
p JSON.pretty_generate("s"), JSON.pretty_generate(nil), JSON.pretty_generate(1.5), JSON.pretty_generate(:sym)
p JSON.generate([Pt.new]).sub(/0x\h+/, "XX"), Pt.new.to_json
class Bag < Hash; end
class List < Array; end
b = Bag.new; b["k"] = 1
p JSON.pretty_generate(b), JSON.generate(List.new([1, 2])), JSON.pretty_generate({ "l" => List.new([1]) })
p JSON.generate({ "r" => (1..2), "t" => :s }), JSON.pretty_generate([{ 1 => { "x" => nil } }])
p JSON.dump({ "a" => [Pt.new] }).sub(/0x\h+/, "XX")
class Name < String; end
p JSON.generate([Name.new("n")]), JSON.pretty_generate(Name.new("n")), Name.new("n").to_json, b.to_json, List.new([1]).to_json
