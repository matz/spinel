# A `&v` is converted ahead of the call even where the builtin leaves its
# block unused: a value that is no Proc, Method, Symbol, Hash or nil raises
# TypeError, after the receiver and the arguments ran.
class K; end
module M; end

def t(n)
  puts "#{n}: #{yield.inspect}"
rescue TypeError => e
  puts "#{n}: #{e.message}"
end
def rd(x) = (puts "read"; x)

t(1) { "a".upcase(&K) }
t(2) { [1].push(2, &M) }
t(3) { { a: 1 }.keys(&String) }
t(4) { 5.to_s(&K) }
t(5) { [3, 1].sort_by(&K) }

k = ARGV.empty? ? K : M
none = ARGV.empty? ? nil : K
num = ARGV.empty? ? 3 : nil
t(6) { "a".upcase(&k) }
t(7) { "a".upcase(&none) }
t(8) { "a".upcase(&num) }
[K, M, 3, nil, "s", :size, proc { 1 }].each do |v|
  t(9) { "a".upcase(&v) }
  t(10) { [1, 2].first(1, &v) }
end

# operands that run code run once, ahead of the conversion
t(11) { "a".dup.upcase(&k) }
t(12) { (1..3).to_a(&k) }
t(13) { rd("a").center(rd(5), rd("*"), &k) }
t(14) { rd("a").center(rd(5), rd("*"), &none) }
t(15) { rd([1, 2]).first(rd(1), &num) }
a = [1]
t(16) { a.push(rd(2), &k) }
p a
t(17) { nil&.foo(&K) }
i = 0
while rd("ab").start_with?("a", &none)
  i += 1
  break if i > 1
end
p i

# ...and a receiver is left as it was
w = [3, nil][ARGV.size]
a = [1]
begin; a.push(rd(2), &w); rescue TypeError => e; puts e.message; end
p a
begin; rd(a).push(5, &w); rescue TypeError => e; puts e.message; end
p a
s = +"x"
begin; s.concat(rd("y"), &w); rescue TypeError => e; puts e.message; end
p s
h = {}
begin; h.store(rd(1), 2, &w); rescue TypeError => e; puts e.message; end
p h
b = [1, 2, 3]
%w[x].each do
  begin; b.insert(rd(1), 9, &w); rescue TypeError => e; puts e.message; end
  begin; b.pop(rd(1), &w); rescue TypeError => e; puts e.message; end
  begin; p b.shift(rd(1), &w); rescue TypeError => e; puts e.message; end
  begin; b.concat([rd(4)], &w); rescue TypeError => e; puts e.message; end
  begin; b.clear(&w); rescue TypeError => e; puts e.message; end
  begin; rd(b).clear(&w); rescue TypeError => e; puts e.message; end
end
p b
