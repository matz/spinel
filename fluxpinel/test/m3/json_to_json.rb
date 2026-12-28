# The #to_json of the json library on core values, a program object with and
# without its own, and with a State or options, beside JSON.generate and
# JSON.dump (the header of a JWS, as acme-client writes it).
require "json"

class Point
  def initialize(x) = @x = x
  def to_s = "P#{@x}"
end

class Tagged
  def initialize(t) = @t = t
  def to_json(*a) = { tag: @t }.to_json(*a)
end

p({ a: 1 }.to_json)
p({ "k" => [1, nil, "s", 2.5, true, false], b: { c: nil } }.to_json)
p [1, "x", nil, { a: [] }].to_json
# The Bignum is a literal: a host build raises for a power that overflows.
p "h\"i\n\u00e9\u2028".to_json, 42.to_json, 1180591620717411303424.to_json, nil.to_json
p 1.5.to_json, true.to_json, false.to_json, :sym.to_json
p Point.new(1).to_json, [Point.new(2)].to_json, { p: Point.new(3) }.to_json
p Tagged.new(1).to_json, [Tagged.new(2)].to_json, { t: Tagged.new(3) }.to_json
p({ a: [1, { b: 2 }] }.to_json(JSON::State.new(indent: "  ", object_nl: "\n", array_nl: "\n")))
p [1, 2].to_json(space: " "), { a: 1 }.to_json(space: " ")
header = { typ: "JWT", alg: "RS256", jwk: { e: "AQAB", kty: "RSA", n: "x-y_z" } }
p header.to_json, header.sort.to_h.to_json
p JSON.generate(header), JSON.generate([1, 2]), JSON.dump(header), JSON.dump([nil, "z"])
p JSON.dump("s"), JSON.dump(nil), JSON.parse(header.to_json) == JSON.parse(JSON.generate(header))

class MyH < Hash; end
class MyA < Array; end
class MyS < String; end
h = MyH.new
h[:k] = MyS.new("v")
p MyH.new.to_json, h.to_json, MyA.new([1, MyS.new("q")]).to_json, MyS.new("q").to_json
p [MyH.new, MyS.new("q")].to_json, { a: MyA.new }.to_json(space: " ")
begin
  [1].to_json(1, 2)
rescue ArgumentError => e
  p e.message
end

class SpecialA < Array
  def to_json(*a) = '"special"'
end
p [SpecialA.new([1, 2])].to_json, { a: SpecialA.new([1]) }.to_json

class SneakyStr < String
  def to_json(*a) = "false"
end
class HasSneakyToS
  def to_s = SneakyStr.new("a\u00e9</script>")
end
class HasBadToS
  def initialize(v) = @v = v
  def to_s = @v
end
p HasSneakyToS.new.to_json
p HasSneakyToS.new.to_json(ascii_only: true)
p HasSneakyToS.new.to_json(JSON::State.new(script_safe: true))
p JSON.generate([HasSneakyToS.new])
class BadEq
  def ==(*) = raise("comparison called")
end
class SubBO < BasicObject; end
class BadClass
  def class = raise("class_boom")
end
[5, nil, true, false, BadEq.new, SubBO.new, BadClass.new].each do |v|
  res = begin
    HasBadToS.new(v).to_json
  rescue TypeError => e
    [e.class, e.message]
  end
  p res
end
begin
  HasBadToS.new(5).to_json(1, 2)
rescue ArgumentError => e
  p [e.class, e.message]
end

module Tagger
  def to_json(state = nil, *)
    "m:" + super(state)
  end
end
Object.include(Tagger)
p Point.new(4).to_json, :sym.to_json, 5.to_json, [1].to_json
p Hash.include?(JSON::Ext::Generator::GeneratorMethods::Hash), Object.include?(JSON::Ext::Generator::GeneratorMethods::Object)
