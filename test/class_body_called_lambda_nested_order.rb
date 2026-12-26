# A called lambda nested after other operands runs after them.
class B
  @n = 0
  x = [@n += 1, -> { @n *= 10; private }[]]
  p @n
  y = [@n += 1, -> { @n *= 10; 7 }.yield]
  p @n
  p y
  z = [@n += 1, -> { @n *= 10; private }.yield]
  p @n
end
class C
  x = [-> { private }[], -> { private }.call]
  def f = 1
end
p C.public_method_defined?(:f)
