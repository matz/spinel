# String#chomp / #chomp! with a nil separator held in a value of more
# than one type, or in a String local that may be nil: nil strips nothing.
s = +"abc\n"
p s.chomp([nil, 1][0])
p s.chomp!([nil, 1][0])
p s
p s.chomp(["c\n", 1][0])

sep = "c\n"
sep = nil if ARGV.size < 9
p s.chomp(sep)
p s.chomp!(sep)
sep2 = "c\n"
sep2 = nil if ARGV.size > 9
p s.chomp(sep2)

def none = nil
p s.chomp(none)

# the receiver mixed as well
t = [+"abc\n", 1][0]
p t.chomp([nil, 1][0])
p t.chomp!([nil, 1][0])
p t.chomp(sep)
p t.chomp([+"\n", 1][0])

# the copy chomp answers is a String of its own
u = +"xyz"
v = u.chomp([nil, 1][0])
u << "!"
p u, v

f = "abc\n".freeze
begin
  f.chomp!([nil, 1][0])
rescue => e
  p e.class
end
begin
  "abc".chomp([1, nil][0])
rescue => e
  p [e.class, e.message]
end
