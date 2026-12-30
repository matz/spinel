require_relative "bigconv"
[0, 5, -1, 4_611_686_018_427_387_904].each { |n| p BigConv.signed(n) }
p BigConv.unsigned(7), BigConv.unsigned(18_446_744_073_709_551_615)
big = 18_446_744_073_709_551_616
p BigConv.digits(big, 10), BigConv.digits(-big, 16), BigConv.digits(big, 36)
[1.9, -1.9, 1e30, 0.0, Float::NAN, -Float::INFINITY].each do |d|
  begin
    p BigConv.from_double(d)
  rescue FloatDomainError => e
    p e.class, e.message
  end
end
