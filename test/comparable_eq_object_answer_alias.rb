# spinel: share
# As comparable_eq_object_answer_alone.rb, where the <=>, the > and the < are
# aliases, and no def has one of those names.
class Base
  attr_reader :n
  def initialize(n) = @n = n
  def check(o) = self == o
  def differs?(o) = self != o
end

class Sign
  def initialize(by) = @by = by
  def above(o) = o.zero? && @by.positive?
  def below(o) = o.zero? && @by.negative?
  alias > above
  alias < below
end

class Child < Base
  include Comparable
  def sign(o) = Sign.new(n - o.n)
  alias_method :<=>, :sign
end

p Child.new(1).check(Child.new(1)), Child.new(2).check(Child.new(1)), Child.new(1).check(Child.new(2))
p Child.new(1).differs?(Child.new(1)), Child.new(1).differs?(Child.new(2))
