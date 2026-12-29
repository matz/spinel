# slice with a Range on the answer of an Enumerable call whose receiver is known only at run time reads that answer.
class Sub
  include Enumerable
  def initialize(*a) = @a = a
  def each(&b) = @a.each(&b)
end
L = [Sub.new(1, 2), [4, 5], { a: 1 }, 1..3]
def flat(e, s) = e.flat_map { |x| [x, s] }.slice(0...-1)
def pairs(e, s) = e.map { |x| [x, s] }.slice(0...-1)
def tail(e) = e.map { |x| x }.slice(1..)
L.each { |e| p flat(e, "|"), pairs(e, "|"), tail(e) }
