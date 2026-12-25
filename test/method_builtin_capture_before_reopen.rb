# A Method of a builtin's method made in a method that runs both before
# and after a reopening defines the name: each Method stands for the
# version live where it was made, as the direct call there does.
def before_reopening(s)
  s.upcase!
end
p before_reopening(+"ab")
def via_m(s) = s.method(:upcase!).call
p via_m(+"cd")
p (+"ef").method(:upcase!).call
class String
  def upcase!
    puts "own upcase!"
    self
  end
end
p before_reopening(+"ab")
p via_m(+"cd")
