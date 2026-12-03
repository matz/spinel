# A count a lazy chain's stage or its first takes, from a local that may
# also hold another kind: converted as an Integer argument is.
n = 2
n = "x" if ARGV.size > 99
a = [1, 2, 3, 4, 5]
p a.lazy.each_slice(n).to_a
p a.lazy.each_cons(n).to_a
p a.lazy.take(n).to_a
p a.lazy.drop(n).to_a
p a.lazy.map { |x| x * 3 }.first(n)
p a.lazy.with_index(n).map { |x, i| x * i }.to_a
p (1..3).lazy.first(n)
p (1..).lazy.map { |i| i * 2 }.first(n)
p (1..).lazy.select(&:odd?).take(n).to_a

f = 2.9
f = "y" if ARGV.size > 99
p a.lazy.each_slice(f).to_a
p (1..).lazy.first(f)

s = 2
s = "z" if ARGV.size < 99
begin
  p a.lazy.each_slice(s).to_a
rescue TypeError => e
  p e.class
end
begin
  p (1..).lazy.first(s)
rescue TypeError => e
  p e.class
end
