# String#bytesplice with its Range operand held in a value of more than
# one type: the form is chosen when the call runs.
s = +"hello"
r = [0..1, 1][0]
s.bytesplice(r, "x")
p s

s = +"hello"
p s.bytesplice(3...3, "x", r)
p s

s = +"hello"
s.bytesplice(r, "abc", r)
p s

s = +"hello"
s.bytesplice(r, "abc", 1..)
p s

# an Integer read out of the same kind of value takes the Integer form
s = +"hello"
n = [1, "a"][0]
s.bytesplice(n, 2, "XY")
p s

# the receiver mixed as well
t = [+"hello", 1][0]
t.bytesplice(r, "x")
p t

# a local that may be nil
q = 1...3
q = nil if ARGV.size > 99
s = +"hello"
s.bytesplice(q, "ZZZ")
p s

# what CRuby refuses
s = +"hello"
[[nil, 1][0], ["a", 1][0], [1.5, 1][0]].each do |a|
  begin
    s.bytesplice(a, "x")
  rescue => e
    p [e.class, e.message]
  end
end
begin
  s.bytesplice(nil, "x")
rescue => e
  p [e.class, e.message]
end
begin
  s.bytesplice(0..1, "x", [nil, 1][0])
rescue => e
  p [e.class, e.message]
end
begin
  s.bytesplice(r, "x", 3)
rescue => e
  p [e.class, e.message]
end
begin
  s.bytesplice([9..10, 1][0], "x")
rescue => e
  p [e.class, e.message]
end
begin
  "abc".bytesplice(r, "x")
rescue => e
  p e.class
end
p s
