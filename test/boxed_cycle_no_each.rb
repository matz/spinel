# A boxed object whose class includes Enumerable and has no #each makes a
# cycle, and the walk of it raises for the missing #each.
class NoEach; include Enumerable; def size = 3; end
class Bare; include Enumerable; end
def try
  p yield
rescue NoMethodError => e
  puts e.message
end
a = [NoEach.new, 1][0]
b = [Bare.new, 1][0]
try { a.cycle(2).size }
try { a.cycle(2).to_a }
try { a.cycle.first(2) }
try { a.cycle(2).next }
try { b.cycle(2).size }
try { b.cycle.first(1) }
