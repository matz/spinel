# The predicates and counts on an instance of a class that mixes
# Enumerable in and has no each raise each's NoMethodError, with or
# without a pattern or a block, where the answer is used as a Boolean or
# an Integer, and on a boxed value that may be such an instance.

class EN; include Enumerable; end
def note(v) = (puts "note #{v}"; v)
def t
  p yield
rescue NoMethodError => e
  p e.message
end
t { EN.new.any?(1) }
t { EN.new.any? }
t { EN.new.any? { |x| puts "never"; x } }
t { EN.new.all?(1) }
t { EN.new.none?(Integer) }
t { EN.new.one?(1) }
t { EN.new.include?(1) }
t { EN.new.member?(note(2)) }
e = EN.new
t { e.all? }
t { e.one? { |x| x } }
def u
  p yield
rescue NoMethodError => e
  p e.message
end
u { EN.new.count }
u { EN.new.count(1) }
u { EN.new.sum }
x = [EN.new, [1]][ARGV.size]
t { x.any?(1) }
t { x.all?(1) }
t { x.none?(1) }
t { x.one?(1) }
t { x.include?(1) }
