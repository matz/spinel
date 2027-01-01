# A name only Time answers (local, utc, gm) that the program gives a builtin
# class answers what the program says: an accessor of String's, one an alias
# or an included module gives, a method of its own, and a builtin method of
# another name.
class Label
  def initialize(s) = @s = s
  def tag = "label #{@s}"
end
module Zoned
  attr_accessor :gm
end
class String
  attr_accessor :local, :own
  alias utc own
end
class Array
  include Zoned
  define_method(:mktime, instance_method(:first))
end
class Stack < Array
  define_method(:gmtime, instance_method(:last))
end
class Fiber
  alias getgm resume
end
class Symbol
  def getutc = Label.new("symbol #{self}")
end

s = "x".dup
s.local = Label.new("local")
s.own = Label.new("own")
a = [1]
a.gm = Label.new("gm")
puts s.local.tag
puts [s, 1][0].local.tag
puts [s, 1][0].utc.tag
puts [a, 1][0].gm.tag
puts [:q, 1][0].getutc.tag
puts [Time.at(0), 1][0].getutc.year
begin
  [s, 1][1].local
rescue NoMethodError
  puts "no local"
end
puts [Label.new("first"), 1].mktime.tag
st = Stack.new
st << Label.new("last")
puts st.gmtime.tag
puts Fiber.new { Label.new("fiber") }.getgm.tag
