# Hash.new with a capacity: that runs something, as the inner write of a
# chain: built at the slot's variant, the default and the capacity run in
# order, and a capacity that is no Integer is CRuby's TypeError
log = []
u = (h = Hash.new((log << :default; 5), capacity: (log << :capacity; 3)))
u.inspect if ARGV.any?
p h[:x], log
v = (g = Hash.new(5, capacity: (log << :again; 3)))
p g[:y], v, log
begin
  w = (k = Hash.new(5, capacity: (log << :bad; "3")))
  p w, k
rescue TypeError => e
  p e.class, log.last
end
