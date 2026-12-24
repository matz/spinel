# An instance of a String subclass is a String where a String method takes a
# pattern: its own bytes are the pattern, whether or not it has a to_str.
class Sep < String; end
class Below < Sep; end
class Own < String
  def to_str = "x"
end
class Plain; end
def t = (p yield) rescue puts("#{$!.class}: #{$!.message}")
s = Sep.new(".")
t { "x.y.z".split(s) }
t { "x.y.z".split(s, 2) }
t { "x.y.z".split(Below.new("."), -1) }
t { "x.y.z".split(Own.new("."), 2) }
t { "x.y.z".split(Plain.new, 2) }
t { "x.y.z".scan(s) }
t { "x.y.z".match(s) }
t { "x.y.z".match?(Sep.new("q")) }
t { "x.y.z".partition(s) }
t { "x.y.z".rpartition(s) }
t { "x.y.z".sub(s, "-") }
t { "x.y.z".gsub(s, "-") }
t { (+"x.y.z").gsub!(s, "-") }
t { (+"x.y.z").sub!(s, "-") }
t { Sep.new("x.y.z").split(s, 2) }
["", ".", " "].each { |q| [-1, 0, 1, 2].each { |l| t { "x.y z.".split(Sep.new(q), l) } } }
