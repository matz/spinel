# JSON.generate and JSON.pretty_generate ask State.generate, the program's own when it defines one, and a State given
# as the options is asked itself.
require "json"

class JSON::State
  def self.generate(obj, opts = nil, io = nil) = "class #{obj.inspect} #{opts.class}"
  def generate(obj, io = nil) = "instance #{obj.inspect}"
end

puts JSON.generate([1], {space: " "})
puts JSON.pretty_generate([2])
puts JSON.pretty_generate([3], {space: " "})
state = JSON::State.new(space: " ")
puts JSON.generate([4], state)
puts JSON.pretty_generate([5], state)
