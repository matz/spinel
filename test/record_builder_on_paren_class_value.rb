# Struct.new and Data.define called on a parenthesized sequence whose
# value may be the builtin or nil: the builtin's call where the value is it
S = (w = Struct; w = nil if ARGV.size > 99; w).new(:a)
x = S.new(1)
p x.a
p [S, nil][0].new(2).a
D = (n = 0; Data).define(:q)
p D.new(q: 3).q
begin
  (v = nil; v).new(:b)
rescue NoMethodError => e
  p e.class
end
