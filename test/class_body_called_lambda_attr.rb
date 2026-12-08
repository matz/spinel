# A lambda or proc a class body calls at once runs its attribute words in
# the body's class.
class A
  -> { attr_accessor :n }.call
end
p A.new.n
a = A.new
a.n = 3
p a.n

class B
  def initialize = @w = 5
  proc { attr_reader :w }.call
  -> { attr_writer :v }.call
  def v = @v
end
b = B.new
p b.w
b.v = :x
p b.v
