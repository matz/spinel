# instance_variable_set on a boxed main checks main as any object's does:
# before main is frozen it writes main's ivar, after it raises FrozenError
# and the ivar keeps its value, by a literal name or a computed one.

@x = 1
@y = "a"
o = Object.new

[self, o].each { |r| r.instance_variable_set(:@x, 2) }
p @x, o.instance_variable_get(:@x)

name = :@y
[self, 1.5].each do |r|
  r.instance_variable_set(name, "b")
rescue => e
  p [e.class, e.message]
end
p @y

self.freeze
o.freeze
main = self
[self, o, 7].each do |r|
  r.instance_variable_set(:@x, 3)
rescue => e
  p [e.class, r.equal?(o) ? :o : e.message]
end
[self, o].each do |r|
  r.instance_variable_set(name, nil)
rescue => e
  p [e.class, r.equal?(main) ? e.message : :o]
end
p @x, @y
both = [self, self].map do |r|
  r.instance_variable_set(:@x, 4)
rescue FrozenError
  :frozen
end
p both, @x
