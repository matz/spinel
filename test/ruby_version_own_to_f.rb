# The program's own String#to_f answers the test.
class String
  def to_f = 1.0
end
p RUBY_VERSION.to_f < 2.7
p RUBY_VERSION.to_i > 2
puts "old" if RUBY_VERSION.to_f < 2.7
