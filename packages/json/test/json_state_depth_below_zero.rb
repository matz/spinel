# spinel: not-cruby -- A depth below zero follows CRuby 4.0.9's json 2.18.0; json 3 refuses it.
# spinel: share
# #depth= takes any depth, so a State below zero still generates, comes back to
# its depth, and lets an error a hook raises through.
require "json"

class Lifted
  def initialize(kids) = @kids = kids

  def to_json(state = nil, *)
    state.depth -= 1
    text = @kids.to_json(state)
    state.depth += 1
    text
  end
end

class Broken
  def to_json(state = nil, *) = raise(IOError, "from the hook")
end

s = JSON::State.new
p s.send(:depth=, -1), s.depth
p s.method(:depth=).call(-2), s.depth
p [1, [2]].to_json(s), s.depth

s = JSON::State.new
puts Lifted.new([1, [2]]).to_json(s), s.depth
puts JSON.generate(Lifted.new([1, [2]]))
puts [1, [2]].to_json({ depth: -1 })

s = JSON::State.new(depth: -1)
begin
  [Broken.new].to_json(s)
rescue IOError => e
  p [e.class, e.message], s.depth
end
