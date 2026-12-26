# A String handed to a class's own singleton inject stays a String.
class G
  def self.inject(x) = x
end
p G.inject("+"), [12, 18].inject("gcd"), [12, 18].reduce("gcd")
