# JSON.generate and JSON.pretty_generate preserve the generated String without calling String#to_s.
require "json"

class String
  def to_s = "changed"
end

p JSON.generate([true], {})
p JSON.pretty_generate([true], {})
state = JSON::State.new(space: " ")
p JSON.generate([true], state)
p JSON.pretty_generate([true], state)
