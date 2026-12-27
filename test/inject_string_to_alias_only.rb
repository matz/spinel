# A String handed to an inject the program makes by alias alone stays a String.
class C
  def echo(x) = x
  alias inject echo
end
p C.new.inject("+")
p [1, 2].inject("+"), [12, 18].reduce("gcd")
