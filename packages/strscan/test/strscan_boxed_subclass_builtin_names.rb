# A method a builtin class has too (<<, concat, [], pos, size), called on an
# instance of a subclass of StringScanner or StringIO read out of a mixed
# Array: it raised NoMethodError.
require "strscan"
require "stringio"

class Sub < StringScanner
end

class Loud < StringScanner
  def concat(s) = super(s.upcase)
end

class Out < StringIO
end

s = [Sub.new(+"ab cd"), 1].first
p s.scan(/(a)b/)
p s[0], s[1]
p s.size
s << "e"
s.concat("f")
p s.rest
p s.concat("g").class

l = [Loud.new(+"ab"), 1].first
l.concat("c")
l << "d"
p l.rest

o = [Out.new, 1].first
o << "a" << 1
p o.string
p o.size
p o.write("b")

p [Sub.new(+"x"), Out.new(+"y"), +"z"].map { |e| (e << "!").class }
