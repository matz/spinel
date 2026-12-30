# With `alias to_str to_s` in Integer, String#=== asks the Integer's ==, and
# Integer#== asks the pattern's own ==, so the boxed matches see true.
class Integer; alias to_str to_s; end
class SS < String; def ==(o) = true; end
s = SS.new("q")
p [1].any?(s)
p [3, "x"].any?(s)
