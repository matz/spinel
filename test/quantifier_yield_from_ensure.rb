# An #each that yields again from an ensure, once the question is settled: the answer stands.
class Seq
  include Enumerable
  def initialize(*a) = @a = a
  def each
    @a.each { |x| yield x }
  ensure
    yield 3
    yield 4
  end
end
p Seq.new(1, 2).one?, Seq.new(1, 2).one?(Integer), Seq.new(1, 2, 3).one?
p Seq.new(1, nil).one?, Seq.new(nil).one?, Seq.new("a").one?(String), Seq.new.one?(3)
p Seq.new(1).any?, Seq.new(nil, 1).all?, Seq.new(1).none?, Seq.new("a").any?(String), Seq.new("a").all?(Integer), Seq.new(1).none?(1)
[Seq.new(1, 2), Seq.new("a")].each { |s| p s.one?, s.one?(String) }
