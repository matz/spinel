# JSON.generate and JSON.dump call the #to_json of an object of the program
# with a JSON::State, as json's generator does, at the depth of the object.
require "json"

class Tag
  def initialize(t) = @t = t
  def to_json(state = nil, *)
    "{\"tag\":#{@t.inspect},\"state\":#{state.is_a?(JSON::State)},\"depth\":#{state.depth}}"
  end
end

class Plain
  def to_s = "plain"
end

class Wrap
  def initialize(v) = @v = v
  def to_json(state = nil, *) = "{\"wrap\":#{state.generate(@v)}}"
end

class Bad
  def to_json(*) = 42
end

p JSON.generate([Tag.new(1), { k: Tag.new(2) }])
p JSON.generate(Tag.new(3)), JSON.dump([Tag.new(4)])
p JSON.generate([Plain.new]), JSON.dump({ p: Plain.new })
p JSON.generate([Wrap.new([1, Wrap.new(2)])])
p JSON.pretty_generate([Tag.new(5)])
p JSON.generate({ a: [Tag.new(6)] }, space: " ")
begin
  JSON.generate([Bad.new])
rescue TypeError => e
  p e.class
end

class MyH < Hash; end
class MyA < Array; end
class MyS < String; end
class OwnH < Hash
  def to_json(*) = "\"own\""
end
h = MyH.new
h[:k] = MyS.new("v")
p JSON.generate(MyH.new), JSON.generate([MyS.new("q")]), JSON.generate(h), JSON.dump(MyA.new([1, MyS.new("r")]))
p JSON.generate([OwnH.new]), JSON.generate({ a: MyA.new }, space: " ")

class Counted < Array
  def initialize(n) = (@n = n; super([n]))
  def to_json(*) = "{\"n\":#{@n},\"size\":#{size}}"
end
class Named < String
  def to_json(*) = "\"named:#{upcase}\""
end
class Keyed < Hash
  def to_json(*) = "{\"keys\":#{keys.size}}"
end
k = Keyed.new
k[:a] = 1
p JSON.generate([Counted.new(3), Named.new("x"), k]), JSON.dump({ c: Counted.new(4) })

class Time
  def to_json(*) = "\"time:#{year}\""
end
p JSON.generate([Time.at(0).utc])

# Class objects with and without custom self.to_json
class PlainCls; end
class CustomCls
  def self.to_json(*) = "\"custom\""
end
class PrettyCls
  def self.to_json(*) = "{\"k\":1}"
end
p JSON.generate(PlainCls), JSON.generate([PlainCls])
p JSON.generate(CustomCls), JSON.generate([CustomCls]), JSON.generate(CustomCls, {}), JSON.dump(CustomCls)
p JSON.pretty_generate(PrettyCls)

# Private to_json must not be invoked (falls back to to_s)
class PrivInst
  def to_s = "priv_inst"
  private
  def to_json(*) = 42
end
class PrivCls
  class << self
    private
    def to_json(*) = 42
  end
end
p JSON.generate(PrivInst.new), JSON.generate(PrivInst.new, {})
p JSON.generate(PrivCls)

# Explicit JSON.dump nesting limit propagated to State
p JSON.dump(Wrap.new([1]), nil, 2)
begin
  JSON.dump(Wrap.new([[]]), nil, 1)
rescue ArgumentError => e
  p [e.class, e.message]
end

# State#depth behavior matches CRuby: an explicit State keeps its depth (0)
# across generate and raise, while an internal State reports its last depth.
$kept_state = nil
class KeepState
  def to_json(state = nil, *)
    $kept_state = state
    state.depth.to_s
  end
end
class BoomState
  def to_json(state = nil, *)
    $kept_state = state
    raise "boom"
  end
end
p JSON.generate([[KeepState.new]]), $kept_state.depth
$kept_state = nil
begin
  JSON.generate([[BoomState.new]])
rescue RuntimeError => e
  p [e.message, $kept_state.depth]
end
st = JSON::State.new
p st.generate([[KeepState.new]]), st.depth
begin
  st.generate([[BoomState.new]])
rescue RuntimeError => e
  p [e.message, st.depth]
end
