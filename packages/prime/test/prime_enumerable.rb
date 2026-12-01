require "prime"

# Prime is the set of all primes, with its instance methods on the class too
p Prime.first(10)
p Prime.each(30).to_a
p Prime.take_while { |x| x < 20 }
p Prime.lazy.select { |x| x % 4 == 1 }.first(5)
p Prime.find { |x| x > 100 }
p Prime.prime?(97), Prime.prime?(91)
p Prime.instance.prime?(2)
p Prime.include?(7), Prime.include?(8)
p Prime.prime_division(1001)
p Prime.int_from_prime_division([[7, 1], [11, 1], [13, 1]])

sum = 0
Prime.each(100) { |x| sum += x }
p sum

last = Prime.each(10) { |x| x * 2 }
p last
