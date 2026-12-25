# `&.` on a number that is never nil calls the method the program gives its
# class, and a value with no nil of its own (true, a Symbol, a Rational, a
# Class) is the value of the call.
class Object
  def big? = false
end
class Numeric
  def big? = self == 3
  def kind = :num
  def nonzero? = :Num
  def half = 1r / 2
  def sort_of = self.class
end
class Integer
  def ok? = !zero?
end
class Float
  def half?(d = 0.5) = self == d
end
def f(q) = q&.big?
p 3&.ok?
p 0&.ok?
p 3&.big?
p 2.5&.big?
p 0.5&.half?
p 2.5&.half?(2.5)
p 3&.kind
x = 0
p x&.ok?
p(x&.ok? ? 1 : 2)
p [x&.ok?, x&.kind]
p x&.ok?.nil?
p "#{x&.kind} #{x&.ok?}"
y = [4, nil]
p y.map { |v| v&.ok? }
p 3r&.big?
p 2i&.big?
p 3r&.nonzero?
r = 3r
p r&.big?
p f(r)
p f(nil)
p 3&.half, 2.5&.half, r&.half, 2i&.half
p x&.sort_of, r&.sort_of, x&.half&.to_s
