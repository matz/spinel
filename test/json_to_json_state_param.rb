# A #to_json with one plain parameter gets the State under JSON.generate.
require "json"

class Opt
  def to_json(state = nil)
    p [state.is_a?(JSON::State), state.depth]
    "1"
  end
end

class Req
  def to_json(state)
    p [state.is_a?(JSON::State), state.depth]
    "2"
  end
end

puts JSON.generate([Opt.new, [Req.new]])
puts JSON.generate(Req.new)
