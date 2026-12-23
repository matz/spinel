p [1, 2, 3].reduce(0) { |a, x| if false then next 1 << 70 end; a + x }
p [1, 2, 3].inject(10) { |a, x| next 2**70 if ARGV.size > 99; a + x }
p [1, 2, 3].reduce { |a, x| if false then next 1 << 70 end; a + x }
p [1, 2, 3].reduce(5) { |a, x| x == 2 ? (1 << 70) : a + x }
p (1..3).reduce(0) { |a, x| if false then next 1 << 70 end; a * 2 + x }
s = 7
p [1, 2].reduce(s) { |a, x| next 1 << 65 if x > 5; a - x }
