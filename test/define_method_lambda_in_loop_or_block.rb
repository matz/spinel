# define_method with a lambda argument in a loop of the class body, or in
# a block whose self is the class, defines the method as the statement does.
class P
  n = 0
  while n < 1
    n += 1
    define_method(:k, -> { @v })
  end
  until n > 1
    n += 1
    define_method(:u, ->(a) { @v + a })
  end
  1.times { define_method(:t, -> { [@v, :t] }) }
  [:x].each do |nm|
    define_method(:w, -> { nm })
  end
  def initialize
    @v = 3
  end
end
o = P.new
p o.k, o.u(4), o.t, o.w
