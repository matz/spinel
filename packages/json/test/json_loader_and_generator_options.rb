# Options as ruby/json 2.18 applies them: the Loader's additions step sees
# the parsed Hash ahead of object_class (a non-Hash object_class turns it
# off) and asks json_creatable?; script_safe and escape_slash are one
# setting, the later wins; allow_duplicate_key: false raises on a Hash whose
# keys of two types write the same name; decimal_class in a nested parse.
require "json"
require "bigdecimal"
class Bag
  def initialize = @h = {}
  def []=(k, v)
    @h[k] = v
  end
  def inspect = "Bag#{@h.inspect}"
end
class Pt
  def self.json_creatable? = true
  def self.json_create(h) = "Pt(#{h['x']})"
end
class Thing
  def self.json_creatable? = false
  def self.json_create(h) = "created"
end
p JSON.parse('{"a":{"b":1}}', object_class: Bag, create_additions: true)
p JSON.parse('{"o":{"json_class":"Pt","x":1}}', object_class: Bag, create_additions: true)
p JSON.parse('{"o":{"json_class":"Pt","x":1}}', create_additions: true)
p JSON.parse('{"json_class":"Thing","v":1}', create_additions: true)
p JSON.generate(["/ "], script_safe: true, escape_slash: false)
p JSON.generate(["/ "], escape_slash: false, script_safe: true)
begin
  JSON.generate({ a: 1, "a" => 2 }, allow_duplicate_key: false)
rescue JSON::GeneratorError => e
  p e.message
end
p JSON.generate({ a: 1, "b" => 2 }, allow_duplicate_key: false)
p JSON.generate({ a: 1, "a" => 2 })
inner = nil
r = JSON.parse('[1.25, "x", 2.0]', decimal_class: BigDecimal, on_load: ->(v) {
  inner ||= JSON.parse('[2.5]', decimal_class: BigDecimal) if v == "x"
  v
})
p r.map(&:class), inner.map(&:class)
NotCreatable = Object.new
p JSON.parse('{"json_class":"NotCreatable","v":1}', create_additions: true)
