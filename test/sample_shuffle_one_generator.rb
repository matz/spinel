# The one generator of the program, whose class is known where it is passed
# (sample_shuffle_any_generator.rb has a program of several), kept in an
# instance variable; its strings are collected while the draws go on.
class Dealer
  def initialize(random) = @random = random
  def pick(cards) = cards.sample(random: @random)
  def hand(cards, count) = cards.sample(count, random: @random)
  def deal(cards) = cards.shuffle(random: @random)
end

class Busy
  def rand(limit)
    made = Array.new(50) { |i| i.to_s * 20 }
    (made.size + limit) % limit
  end
end

cards = Array.new(100) { |i| "card#{i}" }
dealer = Dealer.new(Busy.new)
p dealer.pick(cards), dealer.hand(cards, 3), dealer.hand(cards, 30).last
p dealer.deal(cards).first(3)
whole = 0
300.times { whole += 1 if dealer.deal(cards).uniq.size == 100 && dealer.hand(cards, 20).all?(String) }
p whole
kind = Random
p cards.include?(cards.sample(random: kind))
