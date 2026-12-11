# An empty `[]` / `{}` on the LEFT of `&&` / `||` carries no element type of
# its own either, so the chain took the right operand's type and the
# container was emitted into that slot: `[] || 1` passed an sp_IntArray as
# a boxed value, and `{}.itself || K.new` put a Hash in a K slot.
class K; end
def show(l, v); puts "#{l}: #{v.inspect}"; end

p([] || 1)
p({}.itself || K.new)

show("[] || 1",          [] || 1)
show("{} || 1",          {} || 1)
show("[] && 1",          [] && 1)
show("{} && 1",          {} && 1)
show("({}) || 1",        ({}) || 1)
show("{} || K.new",      ({} || K.new).class)
show("[] || 's'",        [] || "s")
show("[] || nil",        [] || nil)
show("{} || nil",        {} || nil)
show("[] || {}",         [] || {})
show("{} || []",         {} || [])
show("[].dup || 1",      [].dup || 1)
show("{}.freeze && 'x'", {}.freeze && "x")
show("Array.new || 1",   Array.new || 1)
show("[] || [1]",        [] || [1])
show("[] || []",         [] || [])

# the value is a real container
h = {} || {}
h[:a] = 1
show("hash mutated", h)
a = [].freeze || [2]
show("frozen", a.frozen?)
x = [] || 1
x << 2 if x.is_a?(Array)
show("mutated", x)
