p "ab".split(:a, 1)
p "".split(:a, 1)
p "ab".split(1, 1)
p "ab".split(Object.new, 1)
p "ab".split(true, 1)
p "ab".split(nil, 1)
def cut(s, sep, n) = s.split(sep, n)
p cut("ab", :a, 1)
p cut("a,b", ",", 1)
p cut("a,b", ",", 2)
p cut("a b", nil, 1)
sep = ARGV.empty? ? :a : ","
p "ab".split(sep, 1)
p "".split(sep, 1)
seps = [",", :b, /b/, 3]
seps.each do |s|
  p "a,b".split(s, 1)
  begin
    p "a,b".split(s, 2)
  rescue TypeError => e
    p e.message
  end
end
n = ARGV.size + 1
p "x,y".split(:q, n)
[:a, 2, true, Object.new].each do |s|
  begin
    "ab".split(s, 2)
  rescue TypeError => e
    p e.class
  end
  begin
    "ab".split(s, -1)
  rescue TypeError => e
    p e.class
  end
end
"a,b".split(:z, 1).each { |x| p x }
p "ab".split((puts "sep"; :a), (puts "limit"; 1))
begin
  "ab".split((puts "sep"; :a), (puts "limit"; 2))
rescue TypeError => e
  p e.message
end
