# An instance of a String subclass is a String where a method takes a pattern:
# split, partition, rpartition, sub, gsub and scan search for its characters,
# match and match? compile them.
class Sep < String; end
class DeepSep < Sep; end
class Loud < String
  def to_s = "loud"
end
class Other; end

s = Sep.new(",")
d = DeepSep.new(",")
p "a,b,c".split(s), "a,b,c".split(d), "a,b,c".split(s, 2), "a,b,c".split(s, 1), s.split(s)
seen = []
"a,b".split(s) { |x| seen << x }
p seen
p "a,b,c".partition(s), "a,b,c".rpartition(d)
p "a,b,c".sub(s, "-"), "a,b,c".gsub(d, "-")
p "a,b,c".scan(s)
t = +"a,b,c"
t.sub!(s, "-")
t.gsub!(d, "+")
p t
p "a.b".gsub(Sep.new("."), "-"), "a  b".split(Sep.new(" "))
p "a,b".split(Loud.new(","))

p "a,b".match(s)[0], "a,b".match?(d), "a.b".match(Sep.new("a."))[0], "ab".match?(Sep.new(","))

def cut(str, sep) = str.split(sep)
p cut("a,b", s), cut("a,b", ",")

[-> { "a".split(Other.new) }, -> { "a".sub(Other.new, "") }].each do |f|
  f.call
rescue TypeError => e
  puts e.message
end
