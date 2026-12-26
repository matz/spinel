# sample, shuffle and shuffle! with `random:` a generator that is no Random:
# each index is what its own `rand(limit)` answers. The keyword was dropped
# and the global generator drew, a count beside it was a NoMethodError, and a
# value only known at run time took the keyword for the count.
require "securerandom"

class Scripted
  attr_reader :limits

  def initialize(*draws)
    @draws = draws
    @limits = []
  end

  def rand(limit)
    @limits << limit
    @draws.shift || 0
  end
end

module First
  def self.rand(_limit) = 0
end

class Odd
  def initialize(answer) = @answer = answer
  def rand(_limit) = @answer
end

def told(generator)
  answer = yield generator
  puts "#{answer.inspect} #{generator.limits}"
end

def failed
  p yield
rescue TypeError, RangeError => e
  puts "#{e.class}: #{e.message}"
end

ints = [10, 20, 30, 40, 50]
words = %w[a b c]
mixed = [1, "two", :three, nil]
unknown = [words, 7][0]

told(Scripted.new(3)) { |g| ints.sample(random: g) }
told(Scripted.new(3)) { |g| ints.sample(random: g) + 1 }
told(Scripted.new(2)) { |g| words.sample(random: g) }
told(Scripted.new(1)) { |g| mixed.sample(random: g) }
told(Scripted.new(1)) { |g| unknown.sample(random: g) }
told(Scripted.new(1, 0)) { |g| words.sample(2, random: g) }
told(Scripted.new(1, 0)) { |g| unknown.sample(2, random: g) }
told(Scripted.new) { |g| ints.sample(4, random: g) }
told(Scripted.new(4, 1)) { |g| ints.sample(5, random: g) }
told(Scripted.new(2, 1)) { |g| words.sample(2, random: g) }
told(Scripted.new(3, 3, 0)) { |g| ints.sample(3, random: g) }
told(Scripted.new(9, 9, 9, 2)) { |g| (1..40).to_a.sample(10, random: g) }
told(Scripted.new(9, 9, 9, 2)) { |g| (1..40).to_a.sample(11, random: g) }
told(Scripted.new(9, 9, 9, 2)) { |g| (1..60).to_a.sample(18, random: g) }
told(Scripted.new) { |g| [].sample(random: g) }
told(Scripted.new) { |g| [].sample(2, random: g) }
told(Scripted.new(0, 1)) { |g| words.shuffle(random: g) }
told(Scripted.new(0, 1)) { |g| unknown.shuffle(random: g) }
told(Scripted.new(1, 1, 1)) { |g| mixed.shuffle(random: g) }
told(Scripted.new) { |g| ints.dup.shuffle!(random: g) }
told(Scripted.new) { |g| [1].shuffle(random: g) }

p ints.sample(random: First), words.shuffle(random: First)

failed { ints.sample(random: Odd.new(5)) }
failed { ints.sample(random: Odd.new(-1)) }
failed { ints.sample(random: Odd.new(1.9)) }
failed { ints.shuffle(random: Odd.new(nil)) }

# The generator is asked for once, not for every index.
made = 0
ints.shuffle(random: (made += 1; Scripted.new))
p made

# SecureRandom, and a Random where either may come.
p ints.include?(ints.sample(random: SecureRandom))
p unknown.include?(unknown.sample(random: SecureRandom))
p ints.sample(2, random: SecureRandom).size, unknown.sample(2, random: SecureRandom).size
p ints.shuffle(random: SecureRandom).sort == ints
[Random.new(4), First].each { |g| p ints.include?(ints.sample(random: g)) }
seeded = Random.new(9)
p ints.shuffle(random: seeded) == ints.shuffle(random: Random.new(9))
