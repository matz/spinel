# An Array or Hash subclass's own #to_json answers for its instances, and
# its #to_s for them as keys, as json's generator dispatches: in the
# option-free C walk, the pretty walk, the State walk and dump.
require "json"

class ArrayWithToJSON < Array
  def to_json(*) = %{"ArrayWithToJSON#to_json"}
end
class ArrayWithToS < Array
  def to_s = "ArrayWithToS#to_s"
end
class HashWithToJSON < Hash
  def to_json(*) = %{{"h":1}}
end
class HashWithToS < Hash
  def to_s = "HashWithToS#to_s"
end
class PlainSub < Array; end

puts JSON.generate([ArrayWithToJSON.new])
puts JSON.generate(ArrayWithToJSON.new => 1)
puts JSON.generate([ArrayWithToS.new])
puts JSON.generate(ArrayWithToS.new => 1)
puts JSON.generate([HashWithToJSON.new])
puts JSON.generate(HashWithToJSON.new => 1)
puts JSON.generate([HashWithToS.new])
puts JSON.generate(HashWithToS.new => 1)
puts JSON.generate([PlainSub[1, 2]])
puts JSON.pretty_generate([ArrayWithToJSON.new, HashWithToJSON.new, PlainSub[1]])
puts JSON.pretty_generate(ArrayWithToS.new => 1)
puts JSON.generate([ArrayWithToJSON.new, { "a" => HashWithToJSON.new }, PlainSub[3]], indent: " ")
puts JSON.generate({ ArrayWithToS.new => 1, HashWithToS.new => 2 }, space: " ")
puts JSON.dump([HashWithToJSON.new, ArrayWithToJSON.new])
p [ArrayWithToJSON.new].to_json

# json's own round trip of core subclasses through json_class
class SubArray2 < Array
  def to_json(*a)
    { JSON.create_id => self.class.name, "ary" => to_a }.to_json(*a)
  end

  def self.json_create(o)
    o.delete JSON.create_id
    o["ary"]
  end
end
class SubHash2 < Hash
  def to_json(*a)
    { JSON.create_id => self.class.name }.merge(self).to_json(*a)
  end

  def self.json_create(o)
    o.delete JSON.create_id
    self[o]
  end
end
obj = SubHash2["foo" => SubHash2["bar" => true]]
s = JSON(obj)
puts s
again = JSON.parse(s, create_additions: true)
p again.class, again["foo"].class, again == obj
p JSON(JSON(SubArray2["foo"]), create_additions: true)
