# An undef_method whose name is cut out of a String takes that method away.
class U
  def one = 1
  def two = 2
  def self.drop(n)
    m = n[2..]
    undef_method(m)
  end
end
U.drop("x_one")
begin
  U.new.one
rescue NoMethodError => e
  p e.message
end
p U.new.two
