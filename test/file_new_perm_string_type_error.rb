# File.new with a permission argument that is no Integer (a String) is
# CRuby's TypeError, as the open arm a class value's new reaches gives it.
begin
  File.new("/nonexistent-x", "r", "w")
rescue TypeError => e
  p e.class, e.message
end

class Widget
  def initialize(value, parent, key)
    @key = key
  end
  attr_reader :key
end

KINDS = { "w" => Widget, "f" => File }
k = KINDS.fetch("w")
p k.new(1, nil, "w").key
begin
  KINDS.fetch("f").new("/nonexistent-x", "r", "w")
rescue TypeError => e
  p e.message
end
