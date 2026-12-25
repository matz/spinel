# A method a program adds to String or Integer runs for an instance of the
# class or of a subclass the program defines, which it may hand to an object
# of the program's.
class String
  def shout = upcase + suffix
  def suffix = "!"
  def wrapped = Wrap.new(self)
end

class Loud < String
  def size2 = size * 2
end

class Wrap
  def initialize(s) = @s = s
  def show = "<#{@s.shout}>"
end

class Integer
  def twice = self * 2
  def describe = "#{self}:#{twice}"
end

puts "a".shout
puts Loud.new("b").shout
puts "c".wrapped.show
w = Loud.new("d").wrapped
puts w.show
puts 21.describe
words = ["f", Loud.new("g")]
words.each { |s| puts s.wrapped.show }
puts :sym.to_s.shout
puts Loud.new("hh").size2
