# An alias a reopened Symbol (String, Integer, Float) adds over a builtin
# method answers on a value that may hold more than one type, as it does on
# one known to be of that class; a value of a class without the alias still
# raises NoMethodError.
class Symbol
  alias_method :ends_with?, :end_with?
  alias starts_with? start_with?
end

class String
  alias_method :shout, :upcase
end

class Integer
  alias_method :plus, :+
end

class Float
  alias flo floor
end

p :foo.ends_with?("o")
v = [:foo, "x"][0]
p v.ends_with?("o")
p v.ends_with?("x", "oo")
p v.starts_with?("f")
p v.starts_with?("x")

def emi_y(v) = yield(v)
emi_y("emi") { |v| v } if ARGV.size > 99
p emi_y(:foo) { |v| v }.ends_with?("o")

w = [:foo, "x"][1]
begin
  w.ends_with?("o")
rescue NoMethodError => e
  p e.message
end

s = ["abc", :sym][0]
p s.shout
i = [3, "x"][0]
p i.plus(4)
f = [2.75, :f][0]
p f.flo

m = :bar.method(:ends_with?)
p m.call("r")
p :bar.respond_to?(:ends_with?)
p :bar.public_send(:starts_with?, "b")
