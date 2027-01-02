# spinel: share
# An exception superclass above a Comparable class: self == x, self != x and
# an == on what rescue finds ask the class below for its <=>, and not
# Exception#==, which compares class and message.
class AppError < StandardError
  attr_reader :code
  def initialize(code)
    @code = code
    super("error #{code}")
  end
  def same?(x) = self == x
  def differs?(x) = self != x
  def is?(x) = self === x
end

class Ranked < AppError
  include Comparable
  def <=>(o) = code % 10 <=> o.code % 10
end

class Deeper < Ranked
end

def failure(cls, code)
  raise cls.new(code)
rescue AppError => e
  e
end

a = Ranked.new(1)
b = Ranked.new(11)
c = Ranked.new(2)
p a.same?(b), a.differs?(b), a.is?(b), a.same?(c), a.differs?(c), a.is?(c), a == b, a != c
p Deeper.new(1).same?(a), Deeper.new(1).differs?(c), a.same?(AppError.new(21))
# two of the superclass's own are Exception#=='s
p AppError.new(1).same?(AppError.new(1)), AppError.new(1).same?(AppError.new(2)), AppError.new(1).differs?(AppError.new(1))
p AppError.new(1).same?(a)

begin
  raise Ranked.new(3)
rescue AppError => e
  p e == Ranked.new(13), e != Ranked.new(13), Ranked.new(13).same?(e), e.same?(c), e.message
end
p failure(Ranked, 4) == failure(Ranked, 14), failure(Ranked, 4) == failure(Ranked, 5)
p failure(AppError, 4) == failure(AppError, 14)
p [a, c].index(failure(Ranked, 12)), [a, c].include?(failure(Ranked, 13))
