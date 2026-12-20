# The parameter can be boxed at the assignment. Its to_a alias must
# share the newly built Array even when another method widens it.
def append(items)
  items << :tag
end

def relay(items)
  items = Array.new(1, 0)
  other = items.to_a
  append(other)
  p items
end

def choose(items, flag)
  items = flag ? "A".bytes : Array.new(2) { |i| i }
  other = items.to_a
  append(other)
  p items
end

original = [1]
relay(original)
choose(original, true)
choose(original, false)
p original
