# String#to_c and Complex(): a polar form, and i or j in either case as the unit
# (the last digit of a sine or cosine differs between platforms)
def rounded(z) = p([z.real.round(9), z.imaginary.round(9)])
["79@4", "-79@4", "79@-4", "3.5@1", "1/2@1", "3@1/2", "79@4+2i"].each { |s| rounded(s.to_c) }
p "79@0".to_c, "1.5@0".to_c, "0@4".to_c, "0.0@4".to_c, "-0.0@4".to_c, "0@0".to_c
p "79@".to_c, "79@x".to_c
p "Infinity".to_c, "-Infinity".to_c, "Insecure".to_c, "J".to_c, "+j".to_c, "79-4j".to_c, "3J".to_c, "1+Ix".to_c
rounded(Complex("79@4"))
p Complex("1@0"), Complex("1+2J"), Complex("I")
["79@", "79@4i", "1@2x"].each do |s|
  Complex(s)
rescue ArgumentError => e
  puts e.message
end
p Complex("1@2x", exception: false)
