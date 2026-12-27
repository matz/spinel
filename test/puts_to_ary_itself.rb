# puts of an object whose to_ary holds the object itself, and of a String subclass with a to_ary.
require "tempfile"
class S < String; def to_ary = raise("unexpected"); end
class X; def to_ary = (print("a "); [self]); def to_s = "fallback"; end
class Y; attr_accessor :o; def to_ary = ["y", @o]; end
class R; def to_ary = ["a", ["b", X.new], 2]; end
r = [1]
x = X.new
puts x
puts [x]
puts x, 2
puts x, *r
puts x, *[], (n = 1)
y = Y.new; z = Y.new; y.o = z; z.o = y
puts y
puts y, *r
puts [y], *r
puts y, y, *r
puts S.new("text")
puts S.new("text"), *r
puts [S.new("in")], *r
$stdout.puts S.new("t"), x, R.new
Tempfile.create("puts") do |f|
  f.puts S.new("t"), x, y, R.new
  f.puts [x, R.new], *r
  f.flush
  puts
  puts File.read(f.path)
end
# (one an exception left part way prints in full again)
class T; def to_ary = [U.new]; end
class U; def to_s = raise("no"); end
t = T.new
2.times { begin; puts t, *r; rescue => e; puts e.message; end }
2.times { begin; puts t; rescue => e; puts e.message; end }
