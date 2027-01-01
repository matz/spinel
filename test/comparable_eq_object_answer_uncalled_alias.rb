# spinel: share
# As comparable_eq_object_answer_uncalled.rb, where the <=>, the > and the < are
# aliases, and no def has one of those names.
class Sign
  def initialize(by) = @by = by
  def above(o) = o.zero? && @by.positive?
  def below(o) = o.zero? && @by.negative?
  alias > above
  alias < below
end

class Child
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def sign(o) = Sign.new(n - o.n)
  alias_method :<=>, :sign
end

p Child.new(1) == Child.new(1), Child.new(2) == Child.new(1), Child.new(1) == Child.new(2)
p Child.new(1) != Child.new(1), Child.new(1) != Child.new(2)
