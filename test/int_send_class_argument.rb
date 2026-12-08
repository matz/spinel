# An Integer or Float receiver of a send with a run-time name and a Class
# argument: the comparisons raise ArgumentError and div and modulo raise
# TypeError, as the same calls do with a literal name
def t
  yield
rescue => e
  [e.class, e.message]
end

p t { 1.div(String) }
p t { 1.modulo(String) }
p t { 1 < String }
p t { 1.0 >= String }

[:<, :<=, :>, :>=, :div, :modulo, :&].each do |n|
  p t { 1.send(n, String) }
  p t { 1.0.send(n, Integer) } if n == :< || n == :>=
end

n = [:<, :x].first
p t { 1.send(n, String) }
p t { 2.5.send(n, Comparable) }
