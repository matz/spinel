# defined?(m(&v)) asks of the call without its block argument, and converts
# nothing, whatever v is.
def m(*) = 1
v = [:upcase, nil, 3][ARGV.size]
s = :upcase
h = { k: :upcase }
x = "abc"
a = [1, 2]
p defined?([1].map(&v)), defined?(v.to_proc), defined?(m(&v)), defined?(m(&h[:k])), defined?(m(&s))
p defined?(x.foo(&v)), defined?(nope(&v)), defined?(x.upcase(&v)), defined?(m(1, &v))
p defined?(m(*[1], &v)), defined?(h[:k].to_proc), defined?(a.sort(&v)), defined?((m(&v)))
p defined?(m(&v) + 1), defined?(m(&nope)), defined?(m(&@none)), defined?(m(&1.zork)), defined?(m(&:x)), defined?(m(&nil))
n = 0
p defined?(m(&(n += 1; nil))), n
if defined?(a.each(&s)) then puts "each" end
p a.map(&s = :to_s), m(&v)
