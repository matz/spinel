# A String Array constant in a program that calls Object.const_get with a
# name computed at run time: the constant's reads and the const_get result
# use the same Array, and a push or an index store through the const_get
# takes an element of another class, as CRuby does.
NAMES = ["alpha", "beta", "gamma"]
LABELS = ["x", "y"].freeze

NAMES.each_with_index { |s, i| puts "#{i} #{s}" }
NAMES.each { |s| puts s.upcase }
p NAMES.map(&:length)
p NAMES[0]
p LABELS.each_with_index.map { |s, i| "#{s}#{i}" }

name = ["NAMES", "LABELS"][ARGV.length]
p Object.const_get(name)
p Object.const_get(name).length
p Object.const_get("LAB" + "ELS")

TAGS = ["t"]
COUNTS = [1, 2]
Object.const_get(["TAGS"][ARGV.length])[1] = 5
Object.const_get(["COUNTS"][ARGV.length]) << "three"
p TAGS
p COUNTS

# a dynamic public_send of const_get writes the constant's name
class Box
  ITEMS = ["a"]
  def self.show = p(ITEMS)
end
m = [:const_get, :const_get][ARGV.length]
Box.public_send(m, :ITEMS) << 3
Box.show
