# JSON.dump's limit reaches a program's own to_json: its State has that max_nesting
# and the depth of the value, as JSON.generate's max_nesting does.
require "json"
class Box
  def initialize(v) = @v = v
  def to_json(state = nil, *) = state.generate(@v)
end
def t; yield; rescue Exception => e; "#{e.class}: #{e.message}"; end
p t { JSON.dump(Box.new([[]]), nil, 1) }
p t { JSON.dump(Box.new([[]]), nil, 2) }
p t { JSON.dump(Box.new([[]]), nil, 3) }
p t { JSON.dump(Box.new([[]])) }
p t { JSON.generate(Box.new([[]]), max_nesting: 1) }
p t { JSON.generate(Box.new([[]]), max_nesting: 2) }
p t { JSON.generate([Box.new([[]])], max_nesting: 2) }
p t { JSON.generate([Box.new([[]])], max_nesting: 3) }
p t { JSON.generate({ "a" => Box.new([1]) }, max_nesting: 1) }
p t { JSON.generate({ "a" => Box.new([1]) }, max_nesting: 2) }
p t { JSON.generate([[[]]], max_nesting: 2) }
p t { JSON.generate([[[]]], max_nesting: 3) }
p t { JSON.generate([[[]]], max_nesting: 0) }
p t { JSON.dump([[[]]], nil, 2) }
p t { JSON.dump([[[]]], nil, 3) }
p t { JSON.pretty_generate([[Box.new([])]], max_nesting: 2) }
p t { [[[]]].to_json(max_nesting: 2) }
p t { [Box.new([[]])].to_json(max_nesting: 2) }
class Box2; def initialize(v) = @v = v; def to_json(*a) = @v.to_json(*a); end
p t { JSON.generate(Box2.new([[]]), max_nesting: 1) }
p t { JSON.generate([Box2.new([[]])], max_nesting: 2) }
p t { JSON.generate([Box2.new([[]])], max_nesting: 3) }
p t { JSON.generate(Box.new([[]]), max_nesting: 100) }
class Wrap
  def initialize(v) = @v = v
  def to_json(state = nil, *) = "{\"w\":#{state.generate(@v)}}"
end
p t { JSON.dump([Wrap.new([[]])], nil, 3) }
p t { JSON.dump([Wrap.new([[]])], nil, 4) }
p t { JSON.dump(Wrap.new([1]), nil, 1) }
p t { JSON.dump(Wrap.new([[1]]), nil, 1) }
p t { JSON.dump({ "k" => Wrap.new([[]]) }, nil, 2) }
p t { JSON.dump({ "k" => Wrap.new([[]]) }, nil, 3) }
p t { JSON.dump(Wrap.new([[]]), nil, 0) }
p t { JSON.dump(Wrap.new([[]]), nil, nil) }
