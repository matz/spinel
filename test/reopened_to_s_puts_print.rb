# puts, print, IO#write and IO#<< convert an argument by its class's to_s,
# so a program that reopens a builtin class with its own to_s owns what they
# write, as interpolation already did: `class Integer; def to_s(*) = "INT"`
# makes `puts 7` write "INT" in CRuby. They wrote the builtin's digits.
class Integer
  def to_s(*) = "INT"
end
class Float
  def to_s = "FLT"
end
class Symbol
  def to_s = "SYM"
end
class NilClass
  def to_s = "NIL"
end
class TrueClass
  def to_s = "YES"
end

$stdout.puts(7)
puts 7, 1.5, :a
print 7, 1.5, :a, "\n"
STDOUT.puts :a
$stdout.print 2.5, "\n"
$stdout.write(7, "\n")
$stdout << 7 << "\n"
puts nil
puts true, false
def show(v) = puts(v)
show(5)
puts "#{7}"

# an Array puts writes its elements of, and print by Array#to_s (inspect)
puts %w[a b]
print [1, :z], "\n"
puts({a: 1})
p 7
