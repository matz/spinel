# The State a program's #to_json gets, as json's generator hands it on: a
# key's String subclass hook at the depth inside the Hash, a String
# subclass's or a reopened Symbol's hook in the caller's State walk at its
# depth and with its options, and JSON.dump's State with allow_nan true.
require "json"

class SK < String
  def to_json(state = nil) = (puts "key depth #{state&.depth.inspect}"; "\"#{self}\"")
end
class Ko
  def initialize(n) = @n = n
  def to_s = SK.new("k#{@n}")
end
puts JSON.generate({ Ko.new(1) => [[3]], Ko.new(2) => 2 })
puts JSON.generate([{ Ko.new(3) => [4] }])

class SS < String
  def to_json(state = nil) = (puts "ss depth #{state&.depth.inspect} ascii #{state&.ascii_only?.inspect}"; "\"#{self}\"")
end
class Symbol
  def to_json(state = nil) = (puts "sym depth #{state&.depth.inspect} ascii #{state&.ascii_only?.inspect}"; "\"s:#{self}\"")
end
puts JSON.generate([SS.new("a"), [SS.new("b"), :c]], {})
puts JSON.generate([SS.new("a"), [:d]], ascii_only: true)
puts [SS.new("e"), [:f]].to_json(JSON::State.new(ascii_only: true))

class V
  def to_json(state = nil) = (puts "allow_nan #{state.allow_nan?.inspect} max #{state.max_nesting.inspect} depth #{state.depth}"; "1")
end
puts JSON.dump([V.new])
puts JSON.dump({ a: V.new })
puts JSON.dump([V.new], nil, nil, {})

# a key hook that sets state.depth leaves the walk's depth as it was
class DK < String
  def to_json(state = nil) = (state.depth = 100 if state; "\"#{self}\"")
end
class Kd
  def initialize(n) = @n = n
  def to_s = DK.new("d#{@n}")
end
puts JSON.generate({ Kd.new(1) => [[1, 2]], Kd.new(2) => [3] }, indent: "")
