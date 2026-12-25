# The filters where the receiver may be an Array or a Set: the Set's method
# negates what the block answers, in a copy whose call of it is boxed.
require "set"
def keep(events)
  events.select! { |e| !(e == :a) }
  events
end
def drop(events)
  events.reject! { |e| e == :a }
  events
end
def stay(events)
  events.keep_if { |e| e != :b && nil }
  events
end
p keep([:a, :b]), keep(Set.new([:a, :b])).to_a
p drop([:a, :b]), drop(Set.new([:a, :b])).to_a
p stay([:a, :b]), stay(Set.new([:a, :b])).to_a
