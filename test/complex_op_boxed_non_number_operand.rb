# Complex's operators with an operand only the run time types: a number
# computes, a user object with coerce is coerced, anything else raises
# CRuby's "X can't be coerced into Complex".
class Foo; end
class Num
  def coerce(o) = [o, Complex(10, 0)]
end
vals = [Foo.new, [], "s", nil, :sym, 3, 1.5, 2r, Complex(0, 1), Num.new]
vals << 1 if ARGV.size > 99
vals.each do |v|
  begin
    p Complex(1, 2) + v
  rescue TypeError => e
    puts e.message
  end
  begin
    p Complex(1, 2) - v
  rescue TypeError => e
    puts e.message
  end
  begin
    p Complex(1, 2) * v
  rescue TypeError => e
    puts e.message
  end
  begin
    p Complex(1, 2) / v
  rescue TypeError => e
    puts e.message
  end
  begin
    p Complex(1, 2).quo(v)
  rescue TypeError => e
    puts e.message
  end
  begin
    p Complex(1, 2) ** v
  rescue TypeError => e
    puts e.message
  end
  begin
    p Complex(1, 2).fdiv(v)
  rescue TypeError => e
    puts e.message
  end
  p Complex(1, 2) == v
end
