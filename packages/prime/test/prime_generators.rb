require "prime"

p Prime::EratosthenesGenerator.new.take(8)
p Prime::TrialDivisionGenerator.new.take(8)
p Prime::Generator23.new.take(10)

g = Prime::EratosthenesGenerator.new
p [g.succ, g.next, g.succ]
g.rewind
p g.succ

g = Prime::Generator23.new
g.upper_bound = 20
p g.upper_bound
p g.to_a

p Prime.each(7, Prime::TrialDivisionGenerator.new).to_a
p Prime.prime?(1_000_003, Prime::TrialDivisionGenerator.new)
p 84.prime_division(Prime::TrialDivisionGenerator.new)

p Prime::EratosthenesSieve.instance.get_nth_prime(100)
p Prime::TrialDivision.instance[50]

r = []
Prime::Generator23.new.with_index(1) { |x, i| r << [i, x]; break if i == 4 }
p r

e = Prime::EratosthenesGenerator.new.with_index(10)
p e.first(3)
e = Prime::Generator23.new.with_object(:x)
p e.first(2)
