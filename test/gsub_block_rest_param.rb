# A gsub or sub block with a rest parameter takes the match in it
p "foo".gsub("o") { |*params| params.inspect }
p "foo".sub(/o/) { |*params| params.inspect }
p "foo".gsub(/o/) { |*params| params.size.to_s }
p "a1b22".gsub(/\d+/) { |*m| "<#{m.first}>" }
p "a1b22".gsub(/(\d)(\d)?/) { |*m| m.inspect }
p "foo".gsub("o") { |m, *rest| m.upcase + rest.inspect }
p "foo".sub("o") { |m, *rest| m.upcase + rest.inspect }
p "foo".gsub("o") { |*| "0" }

def wrap(s, re)
  s.gsub(re) { |*parts| "[" + parts.join(",") + "]" }
end
p wrap("hello world", /o/)
p wrap("hello world", "l")

s = +"banana"
s.gsub!("a") { |*x| x.length.to_s }
p s
t = +"banana"
p t.sub!(/n/) { |*x| x[0] * 2 }
p t
p t.sub!(/z/) { |*x| x[0] * 2 }

seen = []
"a-b".gsub(/\w/) { |*x| seen << x; "" }
p seen
p "éa".gsub(/./) { |*c| c[0].bytesize.to_s }
p "foo".gsub("o") { |*a, b| a.inspect }
p "foo".gsub("o") { |m = "x", *rest| rest.inspect }
