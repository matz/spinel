require "json"
module Own
  def self.to_json(*a) = "own"
end
class Object
  def to_json(*a) = "obj"
end
class Plain; end
def dump(o) = o.to_json
def dump_plain(o) = o.to_json
p dump_plain(Plain)
p dump(Own), dump(Plain), dump(Plain.new)
