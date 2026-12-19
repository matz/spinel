# The classes Spinel writes in Ruby (ThreadGroup, ObjectSpace::WeakMap) keep
# their state in instance variables of the compiler's own; no reflection of
# the program's sees them, as CRuby's builtins have none.
g = ThreadGroup.new
p g.instance_variables
p g.instance_variable_get(:@threads), g.instance_variable_defined?(:@threads)
p g.instance_variable_get(:@__sp_threads), g.instance_variable_defined?(:@__sp_threads)
puts g.inspect.sub(/0x\h+/, "X")
p [g].inspect.sub(/0x\h+/, "X")
w = ObjectSpace::WeakMap.new
p w.instance_variables
p w.instance_variable_get(:@map), w.instance_variable_defined?(:@__sp_map)
x = [g, w, 1][0]
p x.instance_variables
puts x.inspect.sub(/0x\h+/, "X")
p x.instance_variable_defined?(:@__sp_threads)
p((Marshal.dump(g) rescue $!.class))

# a write of that name is the program's own, apart from the class's state
g.instance_variable_set(:@__sp_threads, :mine)
p g.instance_variable_get(:@__sp_threads)
q = Queue.new
t = Thread.new { q.pop }
g.add(t)
p g.list.size
q << :go
t.join
