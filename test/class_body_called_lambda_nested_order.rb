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
# A later .call stays after a kept literal that does more than set a word.
class D
  @n = 1
  z = [-> { @n *= 10; private }[], -> { @n += 1; private }.call]
  p @n
end
# A kept literal's word after a stored lambda's call is the last word.
class E
  l = -> { private }
  x = [l.call, -> { public }[]]
  def f = 1
end
p E.public_method_defined?(:f)
# A later literal's word after the moved .call is the last word.
class F
  x = [-> { private }[], -> { private }.call, -> { public }[]]
  def f = 1
end
p F.public_method_defined?(:f)
# The moved .call stays after an earlier call that reads the word.
class G
  x = [attr_reader(:a), -> { private }[], -> { private }.call]
  public
end
p G.public_method_defined?(:a)
# An interpolation after the moved .call may run a stored lambda.
class H
  L = -> { public }
  O = Object.new
  def O.to_s = (L.call; "o")
  x = [-> { private }[], -> { private }.call, "#{O}"]
  def f = 1
end
p H.public_method_defined?(:f)
# A moved .call's body that sets an ivar stays after an operand that reads it.
class I
  @n = 1
  x = [@n, -> { private }[], -> { @n = 5; private }.call]
  p x
end
# A Hash key's hash runs between a kept literal and a later .call: when it
# raises, the later .call never runs, so its word does not apply.
class HK
  def hash = raise("key")
end
class HK2
  private
  key = HK.new
  begin
    x = [-> { private }[], {key => 1}, -> { public }.call]
  rescue RuntimeError
  end
  def g = 1
end
p HK2.private_method_defined?(:g)
