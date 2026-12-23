# method(:name) with a name a Range lacks raises NameError on a boxed
# Range too, which the & form makes of a typed one.
class Range
  def mine = 7
end

def t
  p yield
rescue NameError => e
  puts "#{e.class} #{e.name}"
end

r = (1..4)
t { [2].map(&r.method(:+)) }
t { [2].any?(&r.method(:[])) }
t { r.method(:+) }
t { [2].map(&r.method(:nope)) }
t { [2].map(&("a".."b").method(:=~)) }
x = [(1.0..2.0), 1][0]
t { x.method(:nope) }
t { x.method(:<) }
t { [2].map(&x.method(:&)) }
t { x.method(:include?).call(1.5) }
t { [x.method(:count).arity, x.method(:mine).call] }
