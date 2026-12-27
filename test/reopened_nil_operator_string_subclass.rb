# NilClass's own operators beside an instance of a String subclass, whose
# operator is String's, and NilClass's == on a variable that holds nil or an
# object of a plain class.
class NilClass
  def +(o) = 1
  def *(o) = 2
  def %(o) = 3
  def ==(o) = o.to_s == "none"
end
class Name < String; end
class Plain; end

x = Name.new("none")
p x + "a", x * 2, x % 2
puts x + "b"
p nil + 1, nil * 1, nil % 1

names = [Name.new("n"), nil]
names.each { |n| p n + "z" }

def same(v) = p(v == "none", v != "none")
same(nil)
same(Plain.new)

y = ARGV.empty? ? nil : Plain.new
p y == "none", y == "other"
puts "none" if y == "none"
z = ARGV.empty? ? Plain.new : nil
p z == "none", z != "none"
