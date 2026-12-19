# The quotient is converted as a number, even when Complex is reopened.
class Quotient
  def to_f
    5.5
  end
end

class Complex
  def fdiv(other)
    case other.real
    when 1 then "4.5"
    when 2 then nil
    when 3 then false
    when 4 then :invalid
    else Quotient.new
    end
  end
end

[1, 2, 3, 4, 5].each do |n|
  begin
    p 2.fdiv(Complex(n, 2))
  rescue TypeError => e
    puts e.message
  end
end
