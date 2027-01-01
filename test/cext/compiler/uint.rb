require_relative "uint"
[-1, -0.5, 4294967295, 2**63, 2.0**63, -(2**63) - 1, 2**64 - 1, 2**64].each do |n|
  begin
    p Unsigned.uint(n)
  rescue RangeError => e
    p e.message
  end
  begin
    p Unsigned.size(n)
  rescue RangeError => e
    p e.message
  end
end

[nil, true, "x", -2147483649, -2147483648, -(2.0**63), 2.0**64].each do |n|
  begin
    p Unsigned.uint(n)
  rescue TypeError, RangeError => e
    p e.message
  end
end
