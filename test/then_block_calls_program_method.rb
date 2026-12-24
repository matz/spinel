# The block of the builtin `then` on a receiver of several classes calls
# the program's own methods, beside a class that has a `then` of its own
# and a builtin (Time) that answers the same name with an Integer.
class Page
  def initialize(n) = @n = n
  def year = @n > 1 ? @n : nil
  def then(x) = x
end

class Leaf
  def initialize(n) = @n = n
  def year = @n
end

a = [Leaf.new(1), Leaf.new("x"), Time.utc(2001, 2, 3), 5]
p a[0].then { |x| x.year }
p a[1].then { |x| x.year }
p a[2].then { |x| x.year }
p a[0].then { |x| x.year + 1 }
p a[1].then { |x| x.year + "y" }
y = a[1].yield_self { |x| next nil if x.year == 1; x.year }
p y
begin
  a[3].then { |x| x.year }
rescue NoMethodError => e
  puts e.message
end
