# A module's own `to_s` or `name` that takes a value (a formatter) is not what
# `x.class.to_s` calls: no object's class is a module. The class still answers
# its name, in a ternary beside string literals and as a method's result.
module Rank
  def self.to_s(value)
    return nil if value.nil?
    "rank #{value}"
  end

  def self.name(value) = "name #{value}"
end

class Plain; end

def kind(v)
  v.nil? ? "nil" : v == true ? "true" : v.class.to_s
end

def title(v) = v.class.name

[nil, true, 5, [1], "s", Plain.new].each { |v| puts kind(v) }
puts title(5), title(Plain.new), Plain.new.class.to_s
puts Rank.to_s(3), Rank.name(4)
p Rank.to_s(nil)
