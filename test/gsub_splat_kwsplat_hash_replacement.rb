# gsub and sub forwarded a rest Array and a ** Hash: the Hash is the
# replacement, as a trailing Hash is when the call is written out.
def g(*a, **h) = "hello".gsub(*a, **h)
def s(*a, **h) = "hello".sub(*a, **h)
p g("l", "l" => "L")
p g(/l/, "l" => "L")
p g(/l/, l: "L")
p g("l", "x")
p g(/l/, "x")
p s("l", "l" => "L")
p s(/l/, "l" => "L")
p s("l", "x")

class SB < String
  def gsub(*a, **h) = super(*a, **h)
end
p SB.new("foo").gsub(/o/, "o" => "Q")
p SB.new("foo").gsub(/o/, o: "Q")
p SB.new("foo").gsub("o", "o" => "Q")
p SB.new("foo").gsub(/o/, "x")
