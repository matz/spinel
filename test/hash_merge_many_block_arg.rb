# Resolve every conflict using the same Proc. Convert it once, after
# evaluating the sources, before converting the first source to a Hash.
class Source
  def to_hash
    puts "hash"
    {1 => 3}
  end
end

class Resolver
  def to_proc
    puts "proc"
    proc { |_, old, value| p [old, value]; old + value }
  end
end

h = {1 => 2}
p h.merge(Source.new, (puts "last"; {1 => 4}), &Resolver.new)
p h

# The second argument is already bound when the first conflict runs.
later = {1 => 4}
p h.merge({1 => 3}, later) { |_, old, value| later = {1 => 99}; old + value }
p later

def accumulate(h, first, rest, &block)
  h.update(first, *rest, &block)
end

seen = []
r = accumulate(h, {1 => 3}, [{1 => 4}]) { |key, old, value| seen << key; [old, value] }
p r.equal?(h), h, seen

t = {x: 2}
p t.merge!({x: 3}, {x: 4}, &(puts "resolve"; proc { |_, old, value| old + value }))
p t

# Boxed source expressions may widen a typed receiver through an alias.
u = {1 => 2}
sources = [{1 => 3}, {1 => 4}]
other = u
other.update(sources[0], sources[1]) { |_, old, value| [old, value] }
p u

# One call site can yield Symbols on a user method and Integers on Hash.
class CustomMerge
  def merge(*sources)
    yield :key, :old, :new
  end
end

def resolve(receiver)
  receiver.merge({1 => 3}, {1 => 4}) { |_, old, value| [old, value] }
end
p resolve(CustomMerge.new), resolve({1 => 2})
