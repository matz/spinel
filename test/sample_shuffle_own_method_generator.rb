# sample and shuffle with a generator in a program that has a `sample` and a
# `shuffle` of its own: an Array's draws still come from the generator, the
# program's own method takes its keyword as it was passed, and what is no
# generator is an error, not a draw from the global one.
require "securerandom"

class First
  def rand(_limit) = 0
end

class Survey
  def sample(random:) = "survey by #{random.class}"
  def shuffle(random:) = "shuffled by #{random.class}"
end

first = First.new
cards = %w[a b c d]
p cards.sample(random: first), cards.sample(2, random: first), cards.shuffle(random: first)
p cards.dup.shuffle!(random: first)
p Array.new(20) { cards.sample(random: first) }.uniq
puts Survey.new.sample(random: first), Survey.new.shuffle(random: first)
p cards.include?(cards.sample(random: SecureRandom))

begin
  cards.sample(random: Survey.new)
rescue NoMethodError => e
  puts e.message[/method 'rand'/]
end
begin
  cards.shuffle(random: 3)
rescue NoMethodError => e
  puts e.message[/method 'rand'/]
end
