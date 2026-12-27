# A String handed to a reduce the program makes by alias_method alone stays a String.
class C
  def echo(x) = x
  alias_method :reduce, :echo
end
p C.new.reduce("gcd")
p [1, 2].inject("+"), [12, 18].reduce("gcd")
