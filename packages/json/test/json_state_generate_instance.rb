# State.generate does not call an instance's #generate, so a program that defines one changes only what it asks itself.
require "json"
require "stringio"

class JSON::State
  def generate(obj, io = nil) = "mine"
end

puts JSON.generate({"a" => 1}, {space: " "})
puts JSON.pretty_generate({"a" => [1]})
puts JSON::State.generate([1, 2], {array_nl: "\n"}, nil)
io = StringIO.new
p JSON::State.generate([1], nil, io).equal?(io), io.string
state = JSON::State.new(space: " ")
puts JSON.generate([1], state), state.generate([1])

class Layout
  def to_h = {indent: "\t"}
end
puts JSON.pretty_generate({"a" => [1]}, Layout.new)
begin
  JSON.pretty_generate([1], 5)
rescue TypeError => e
  puts e.message
end
