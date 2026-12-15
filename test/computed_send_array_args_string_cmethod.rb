# A computed __send__ whose arguments are Arrays, beside a class method
# whose inline signature takes Strings: the class method's arm converts
# the Arrays (raising TypeError if it ran), and the call reaches C#reduce.
class C
  #: (String, String, Integer) -> String
  def self.parse(s, f, i) = s.upcase + f + i.to_s
  def reduce(a, b, x) = x
  def size_of(a, b, x) = a.size + b.size
end
def dispatch(obj, name, a)
  obj.__send__(name, a, a, a[0])
end
p C.parse("x", "a", 1)
obj = [C.new, "s", 1, nil, true][ARGV.size]
p dispatch(obj, ARGV.fetch(0, "reduce").to_sym, [1, "s", nil])
p dispatch(obj, :size_of, [7, 8])
begin
  dispatch("s", :reduce, [1])
rescue NoMethodError => e
  puts e.message
end
