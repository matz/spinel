class Symbol
  def ==(o) = true
end
class Range
  alias eq_without ==
  def ==(o)
    puts "=="
    eq_without(o)
  end
end
xs = [(1.0..2.0), 0]
p(xs[0] == (1.0..2.0))
