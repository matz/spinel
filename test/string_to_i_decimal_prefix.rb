# String#to_i with no base reads the explicit decimal prefix (0d24 is 24), as
# to_i(10) and Integer() do; the prefix alone, or one not followed by a digit,
# is 0. The bare to_i stopped at the d and answered 0.
p "0d24".to_i
p "-0d24".to_i
p "0x1f".to_i
p "0b11".to_i
p "077".to_i
p "0d24".to_i(10)
p "0d".to_i
p "0dx".to_i
p " +0D7".to_i
