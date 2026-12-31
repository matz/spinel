# String#to_f accepts a hexadecimal prefix after an explicit sign.
["0xff", " 0x10", "-0xff", " +0X1.8p3", "-0xa_b", "+0x.8p2",
 "-0x1.2p-1tail", "+0x1_2", "-0x1__1", "-0x", "-0xg", "-0x0",
 "-1_2.3e+2", "+0.25", "1.2tail"].each do |s|
  p s.to_f
end
p ("-0x" + "0" * 160 + "ff").to_f
