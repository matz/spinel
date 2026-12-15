# A boxed scan returns its receiver and a dynamic-pattern substitution reads the same subject.
def choose(s, flag) = flag ? s : 42
s = +"aba"
p choose(s, true).scan(/a/) { |m| m.upcase }.equal?(s)
pattern = Regexp.new("a")
p choose(s, true).gsub(pattern) { |m| m.upcase }
begin
  choose(s, false).scan(/a/) { |m| m.upcase }
rescue NoMethodError => e
  p e.class
end
