# A splat supplies each source in order, even through a block parameter.
def combine(h, sources, &block)
  h.merge(*sources, &block)
end

h = {1 => 2, :tag => "mixed"}
sources = [{1 => 3}, {1 => 4}]
p combine(h, sources) { |_, old, value| old + value }
p combine(h, sources)
p h

# A Proc sees every conflict and shares its captures with the caller.
seen = []
resolver = proc { |key, old, value| seen << [key, old, value]; old + value }
r = h.update(*sources, &resolver)
p r.equal?(h), h, seen

# A break leaves the entire call and keeps just the earlier writes.
s = {"x" => 2}
others = [{"x" => 3}, {"x" => 4}]
p s.merge!(*others) { |_, old, value| break :stop if value == 4; old + value }
p s

# A boxed receiver uses the same conflict path.
t = {x: 2}
more = [{x: 3}, {x: 4}]
p [t, :other][0].update(*more) { |_, old, value| old + value }
p t

# A forwarded literal keeps its caller's captures and return target.
def relay(h, sources, &block)
  combine(h, sources, &block)
end
def forward(h, sources, &block)
  relay(h, sources, &block)
end
def with_return(h, sources)
  forward(h, sources) { |_, old, value| return old if value == 4; old + value }
  :missed
end
p with_return(h, sources)
keys = []
p forward(h, sources) { |key, old, value| keys << key; [old, value] }
p keys

# The second conflict can receive a different kind of value.
n = {1 => 2}
n.update(*sources) { |_, old, value| old.nil? ? :second : nil }
p n
