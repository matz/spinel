# Main's singleton method answers a bare call in an Object method on main;
# another self reaches Object's method_missing.
def self.helper(*a) = [:main, a.size]
class Object
  def method_missing(n, *a) = [:mm, n, a.size]
  def run = helper
  def run2 = helper(1)
end
p run, run2
p Object.new.run, Object.new.run2
