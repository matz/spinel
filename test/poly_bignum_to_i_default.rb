# A boxed Bignum's to_i and to_int are the Bignum itself in the default
# mode too, where the program makes one; a boxed small Integer, String or
# Float still answers as before.
big = 2 ** 70
ARGV.each { big = StandardError.new("e") }
p big.pow("1".to_i).to_i
p big.to_int
p big.to_i + 1
def poly(x) = x
poly("s")
p poly(12).to_i, poly("34").to_i, poly(5.9).to_i
p poly(big).to_i == big
