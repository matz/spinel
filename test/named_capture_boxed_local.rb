# /(?<name>...)/ =~ str where the local name already holds an Integer, a
# Float or a Symbol: the capture (or nil) is stored into the boxed local.
word = 0
if /(?<word>\w+)/ =~ "hello world"
  p word
end
num = 1.5
/(?<num>\d+)/ =~ "abc"
p num
sym = :s
p(/(?<sym>[a-z])(?<n2>\d)?/ =~ "x")
p sym, n2
