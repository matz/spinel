# spinel: int64 -- assumes a 64-bit Integer (values or arithmetic past 2^31); not run on a 32-bit target
# Under --int-overflow=promote, String#to_r reads a value whose terms are
# past the machine word as a big Rational, as CRuby and Rational(String) do,
# where it raised RangeError. A value that fits is still a small Rational.
s = ARGV[0] || "123456789012345678901234567890"
p s.to_r
p "-#{s}".to_r
p "  +#{s}xyz".to_r
p "1/#{s}".to_r
p "0.#{s}".to_r
p ".#{s}".to_r
p "#{s}.".to_r
p "#{s}e".to_r
p "#{s}e5".to_r
p "1e-40".to_r
p "1e40".to_r
p "3.5e-30/7".to_r
p "1_000_000_000_000_000_000_000/3".to_r
p "0_0_1#{s}".to_r
p "#{s}/0".to_r rescue p $!
p "0/#{s}".to_r
p "#{s}/x".to_r
p "#{s}/1_0".to_r
p "9223372036854775808".to_r
p "-9223372036854775808".to_r
p "-9223372036854775808/3".to_r
p "1/9223372036854775808".to_r
p "12/4".to_r, "abc".to_r, "1.5".to_r
x = "#{s}".to_r
p x * 2, x.class
h = {a: s, b: 1}
p h[:a].to_r
