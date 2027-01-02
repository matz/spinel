# reverse_each of a class whose each takes keywords: with no block it walks nothing yet
class K
  extend Enumerable
  class << self
    attr_accessor :from
    def each(step: 1)
      p [:answer, yield(from)]
      yield from + step
      self
    end
  end
end
K.from = 1
e = K.reverse_each
f = K.reverse_each(step: 5)
K.from = 2
p e.to_a, f.to_a
p K.send(:reverse_each, step: 3) { |x| p x }.equal?(K)
