# spinel: int64
require "prime"

# Integer#prime? on both sides of the Miller-Rabin cutoff (0xffff)
p (-3..30).select(&:prime?)
p [65_521, 65_537, 65_539, 1_000_003, 1_000_000_007, 2_147_483_647].map(&:prime?)
p [65_535, 1_000_001, 1_000_000_005, 2_147_483_649, 3_215_031_751].map(&:prime?)

# factorization and back
p 360.prime_division
p -12.prime_division
p 1.prime_division
p 97.prime_division
p 2**10 * 3**4 * 7
p (2**10 * 3**4 * 7).prime_division
p Integer.from_prime_division([[2, 3], [3, 2], [5, 1]])
p Integer.from_prime_division([[-1, 1], [2, 2], [3, 1]])
begin
  0.prime_division
rescue ZeroDivisionError => e
  puts "ZeroDivisionError"
end

def each_prime_upto(n)
  primes = []
  Integer.each_prime(n) { |x| primes << x }
  primes
end
p each_prime_upto(30)
