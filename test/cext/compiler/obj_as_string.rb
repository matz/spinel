require_relative 'obj_as_string'

class Named
  def to_s = "named"
end

class NotAString
  def to_s = 1
end

s = +"text"
p CextObjAsString.as_string(s).equal?(s)
p CextObjAsString.as_string(42)
p CextObjAsString.as_string(:sym)
p CextObjAsString.as_string(nil)
p CextObjAsString.as_string(1.5)
p CextObjAsString.as_string(Named.new)
p CextObjAsString.as_string(NotAString.new).sub(/0x\h+/, "0x")
