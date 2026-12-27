# max(n) of a beginless Integer Range the program holds as any Range, or
# through its Method, reads its greatest members from the end.
r = (..3)
r = 1..2 if ARGV.size > 9
p r.max(2)
p r.max
p r.max(0)
p r.method(:max).call(2)
p (..1).method(:max).call(2)
e = (...3)
e = 1..2 if ARGV.size > 9
p e.max(2)
f = (..3.5)
f = 1..2 if ARGV.size > 9
begin
  p f.max(2)
rescue TypeError => x
  p x
end
