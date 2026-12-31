require "json"
module Own
  def self.to_json(*a) = 1
end
class Object
  def to_json(*a) = "obj"
end
class Plain; end
def dump(o) = o.to_json
def dump_cls(c) = c.to_json
p dump(Own), dump(Plain), dump(Plain.new)
p dump_cls(Own), dump_cls(Plain)
