# A Class value in an ivar, called by a class method named like an
# iterator with arguments and a block (`@k.each(10) { }`): the class-side
# arm gets the arguments (it was passed none, so the method saw its
# defaults, or raised ArgumentError), and the call's value is the class
# method's answer.
class K
  def self.each(limit = nil)
    n = 0
    while limit.nil? || n < limit
      n += 1
      break if n > 100
      yield n
    end
    limit
  end
end
class L
  def self.each(a, b) = yield(a + b)
end
@k = K
r = []
p @k.each(3) { |x| r << x }
p r
p @k.each(4) { |x| break x * 10 if x == 2 }
@l = L
p @l.each(2, 5) { |x| x + 1 }
@k = [7, 8]
@k.each { |x| p x }
