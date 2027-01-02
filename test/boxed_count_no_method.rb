# count(x) on a value with no Enumerable is a NoMethodError, whatever holds it.
def count_in(t, x)
  p t.count(x)
rescue NoMethodError, TypeError => e
  puts "#{e.class} #{e.message[0, 60]}"
end
S = Struct.new(:a, :b)
count_in(Rational(9, 4), 1)
count_in(Complex(1, 2), 1)
count_in(proc { }, 1)
count_in(/a/, 1)
count_in(String, 1)
count_in(Comparable, 1)
count_in(7, 1)
count_in(:a, 1)
count_in(nil, nil)
count_in(Time.at(0), 1) rescue 0
count_in(1.0..2.0, 1)
count_in(S.new(1, 1), 1)
count_in([1, 2, 1], 1)
count_in({ a: 1 }, [:a, 1])
count_in(1..3, 2)
count_in("banana", "a")
count_in([3, 3].each, 3)
count_in(1..2.5, 2)
count_in(1...3.0, 3)
# Process.times, a Struct of the core's own
t = Process.times
count_in(t, :absent)
def has(v, x) = v.count(x) > 0
p has(t, t.utime), has([1], 2)
