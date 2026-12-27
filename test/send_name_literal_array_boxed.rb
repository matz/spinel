# a send of a computed name which stores into an Array literal builds the literal as a general Array
vb = [1, "b"][ARGV.size + 1]
%i[unshift push prepend append <<].each do |m|
  nm = [m, :size][ARGV.size]
  p ["a"].send(nm, vb), [1].public_send(nm, vb), [1.5].__send__(nm, vb), [:s].send(nm, vb)
end
p ["a"].send([:insert, :size][ARGV.size], 1, vb)
p ["a"].send([:fill, :size][ARGV.size], vb)
p ["a"].send([:[]=, :size][ARGV.size], 0, vb), ["a"].send([:concat, :size][ARGV.size], [vb])
p ["a"].send([:include?, :size][ARGV.size], vb), ["a"].send([:index, :size][ARGV.size], vb)
p ["a"].send([:delete, :size][ARGV.size], vb)

# nil into a literal of Strings
p ["a"].unshift(nil), ["a"].send([:prepend, :size][ARGV.size], nil)

# a Class as the index of a general Array
general = [1, "a"]
p((general[Integer] rescue $!.class))

# an object of a class of the program, stored and as an index of the general Array
class Ob; def inspect = "ob"; end
St = Struct.new(:a)
p [1, 2].send([:push, :size][ARGV.size], Ob.new), [1.5].send([:<<, :size][ARGV.size], St.new(1))
p ["a"].send([:fill, :size][ARGV.size], Ob.new), [1, 2].send([:unshift, :size][ARGV.size], Ob.new)
