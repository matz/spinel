# is_a?, kind_of? and instance_of? given a literal that is no class or
# module raise TypeError after the receiver runs, on a typed receiver, a
# boxed one and through a send by a run-time name.
def t
  yield
rescue TypeError => e
  [e.class, e.message]
end
v = [[3, 1], 0][ARGV.size]
w = [3, 1]
p t { v.is_a?(1) }
p t { w.is_a?(1) }
p t { v.kind_of?("s") }
p t { w.instance_of?(:sym) }
p t { 5.is_a?(nil) }
p t { nil.kind_of?([Integer]) }
p t { (puts "ran"; w).is_a?(2.5) { } }
n = [:is_a?, :itself][ARGV.size]
p t { v.send(n, 1) }
p t { w.send(n, 1) }
p t { 5.public_send([:kind_of?, :itself][ARGV.size], "x") }
p w.is_a?(Array), v.kind_of?(Integer)
