# An Object (or another builtin with no #each, a Time) has no Enumerable
# methods: `sum` with a seed answered the seed, and `inject` / `reduce`
# with an operator not written as a Symbol converted the operator first and
# raised TypeError. Both raise NoMethodError for the receiver, as CRuby does.

def try
  p yield
rescue NoMethodError, TypeError => e
  p e.class
  puts e.message
end

o = Object.new
try { o.sum(3) }
try { o.sum(0.5) }
try { o.inject(5) }
try { o.reduce(5) }
try { o.inject(:+) }
op = :+
try { o.inject(1, op) }
t = [Time.at(0), 1][0]
try { t.sum(3) }
try { t.inject(5) }

# an Enumerable receiver keeps its answer, and its operator check
a = [[1, 2], 1][0]
try { a.sum(3) }
try { a.inject(5) }
try { a.inject(10, op) }
try { a.inject("+") }

# an object of the program's with no each has no sum either
class Plain; end
try { [Plain.new, 1][0].sum(3) }

# the arguments run before the receiver is asked
n = 0
try { t.inject(n += 1) }
p n
try { t.inject(n += 1, n += 1) }
p n
