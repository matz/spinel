# A called lambda nested after other operands runs after them.
class B
  @n = 0
  x = [@n += 1, -> { @n *= 10; private }[]]
  p @n
  y = [@n += 1, -> { @n *= 10; 7 }.yield]
  p @n
  p y
end
