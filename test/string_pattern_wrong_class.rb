# sub, gsub, scan, match and partition with a pattern that is neither a
# String nor a Regexp raise CRuby's TypeError, with and without a block
def t
  yield
rescue TypeError => e
  puts e.message
end

s = +"one"
b = ["one", 1].first
t { s.sub(5) { "2" } }
t { s.sub!(:o) { "2" } }
t { s.gsub(1.5) { "2" } }
t { s.gsub!([1]) { "2" } }
t { s.sub(5, "x") }
t { s.gsub(:o, "x") }
t { b.sub(5) { "2" } }
t { b.gsub(:o) { "2" } }
t { b.sub(1.5, "x") }
t { b.gsub(nil, "x") }
t { s.scan(5) }
t { s.scan(:o) { } }
t { s.match(5) }
t { s.match?(:o) }
t { s.partition(5) }
t { s.rpartition(nil) }
q = [nil, 2].first
t { s.sub(q) { "2" } }
t { s.sub(q, "x") }
t { b.gsub(q) { "2" } }
t { b.gsub(q, "x") }

def seen = (puts "arg"; "x")
t { s.sub(5, seen) }
puts s

# the replacement is converted before the pattern is looked at
def u
  yield
rescue TypeError => e
  puts e.message
end
br = [5, ""][ARGV.size]
h = [{ "o" => "0" }, 1][ARGV.size]
u { (+"one").sub(5, 5) }
u { s.gsub(2**70, 5) }
u { "one".freeze.sub(5, nil) }
u { s.sub(5, br) }
u { s.sub(q, 5) }
u { b.sub(5, 5) }
u { s.sub(q, br) }
u { b.gsub(q, br) }
u { s.sub(5, h) }
u { s.sub(5, 5) { } }

# a pattern that may be nil is named by what it holds
def wrong
  yield
rescue TypeError => e
  puts e.message
end
o = "one".dup
bx = ["one".dup, 1][0]
["z", "n"].each do |k|
  wrong { o.sub("one".index(k), "x") }
  wrong { o.gsub!("one".index(k), "x") }
  wrong { o.scan("one".index(k)) }
  wrong { bx.sub("one".index(k), "x") }
  wrong { bx.partition("one".index(k)) }
end

# a `&expr` argument runs before the pattern is checked
def made = (puts "made"; proc { "y" })
wrong { o.sub(5, &made) }
wrong { o.scan(5, &made) }
wrong { o.partition(5, &made) }

# the replacement converts after the `&expr` argument, and a Hash passes
class Loud
  def to_str = (puts "to_str"; "R")
end
wrong { o.sub(5, Loud.new, &made) }
wrong { o.gsub(5, {}, &made) }
begin
  o.sub!(5, 5, &made)
rescue TypeError => e
  puts e.message
end
