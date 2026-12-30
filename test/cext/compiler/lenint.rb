require_relative "lenint"
p LenInt.lengths("", [])
p LenInt.lengths("é\0x", [1, 2, 3])
[-2147483649, -2147483648, 2147483647, 2147483648].each do |n|
  p LenInt.narrow(n)
rescue RangeError => e
  p e.message
end
