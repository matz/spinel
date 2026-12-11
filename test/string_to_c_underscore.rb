# String#to_c and Complex(str) take a single "_" between two digits, in
# the integer part, the fraction and the exponent; a doubled, leading or
# trailing one ends the number.
p "1_000".to_c
p "3_0+4_0i".to_c
p "-1_2-3_4i".to_c
p "1_0i".to_c
p "1_0.0_1".to_c
p "1_0.5_0e1_0".to_c
p "2_0e-1_0i".to_c
p "1__0".to_c
p "_10".to_c
p "10_".to_c
p "1._5".to_c
p "1e_5".to_c
p "1_e5".to_c
p "1.5_".to_c
p Complex("1_000")
p Complex("3_0+4_0i")
p Complex("1__0", exception: false)
p Complex("1_", exception: false)
p Complex("_1", exception: false)
