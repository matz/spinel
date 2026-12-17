# String reopened with an initialize that reads the constant its String.new is
# assigned to: the read raises NameError there, and reads the String after.
class String
  def initialize(*)
    puts X.length
  rescue NameError
    puts "not yet"
  end
end
X = String.new("a")
X << "b"
p X, X.length, [X], "#{X}c", Object.const_get(:X)
