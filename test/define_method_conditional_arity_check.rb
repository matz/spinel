# define_method with a lambda or a block under a condition the run decides
# checks the argument count as the method does.
class P
  if ARGV.size < 99
    define_method(:f, ->(a) { a + 1 })
    define_method(:g) { |a| a * 2 }
  end
end
o = P.new
p o.f(1), o.g(3)
begin; o.f(1, 2); p :no_error; rescue ArgumentError => e; p e.message; end
begin; o.f; p :no_error; rescue ArgumentError => e; p e.message; end
begin; o.g(1, 2); p :no_error; rescue ArgumentError => e; p e.message; end
class Q
  def k(a, b) = a + b
  if ARGV.size < 99
    define_method(:k, ->(a) { a })
  end
end
q = Q.new
p q.k(5)
begin; q.k(1, 2); p :no_error; rescue ArgumentError => e; p e.message; end
