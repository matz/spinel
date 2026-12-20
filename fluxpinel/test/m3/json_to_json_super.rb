# A #to_json of a Hash, Array or String subclass that calls super writes the
# value's own form, as json's generator method does: the walk does not call
# the subclass method again for the value. A nested subclass instance still
# goes through its own #to_json.
require "json"
class HWIA < Hash
  def to_json(state = nil, *)
    if state.is_a?(JSON::State)
      super(state)
    else
      "custom"
    end
  end
end
class Arr < Array
  def to_json(*a) = super
end
class Str < String
  def to_json(*a) = super(*a)
end
h = HWIA.new
h["a"] = 1
h["b"] = [1, Arr.new([2, 3]), Str.new("x")]
puts JSON.generate(h)
puts JSON.generate([h])
puts JSON.generate({ "k" => h })
puts h.to_json
puts JSON.pretty_generate(h)
puts Arr.new([1, h]).to_json
puts JSON.generate(Str.new("q\"z"))
class H2 < Hash
  def to_json(*a)
    "[" + super(*a) + "]"
  end
end
class A2 < Array
  def to_json(*a) = "<" + super + ">"
end
class S2 < String
  def to_json(*a) = super.upcase
end
class H3 < H2
  def to_json(*a) = "(" + super + ")"
end
h = H2.new; h[:a] = A2.new([S2.new("x"), H3.new])
puts JSON.generate(h)
puts h.to_json
puts h.to_json(indent: " ", object_nl: "\n")
puts JSON.pretty_generate([h])
puts H3.new.to_json
puts({ S2.new("k") => 1 }.to_json)
begin
  h.to_json(1, 2)
rescue ArgumentError => e
  puts e.message
end
o = Object.new
def o.to_json(*a) = JSON.generate({ "o" => H2.new }, *a)
puts JSON.generate([o])
