# main's singleton methods (def self.m at the top level) reached by a
# send with a run-time name, and asked by respond_to?.
p respond_to?(:foo)
def self.foo = 1
def self.format(*a) = "mine"
p send(%w[foo].sample)
p send(%w[to_s].sample)
p((Object.new.send(%w[foo].sample) rescue $!.class))
p((public_send(%w[foo].sample) rescue $!.class))
p send([:foo, 1][0])
p send(%w[format].sample, "%d", 3)
p respond_to?(%w[foo].sample)
p respond_to?(:foo)
p self.respond_to?(:foo, true)
p Object.new.respond_to?(:foo)
o = Object.new
p((o.send(:foo) rescue $!.class))
p((o.send(%w[foo].sample) rescue $!.class))
p self.send(%w[foo].sample)
# (main's singleton format hides Kernel#format from no other receiver)
p Object.new.send(:format, "%d", 3)
p Object.new.send(%w[format].sample, "%d", 4)
p o.send(:format, "%d", 5)
