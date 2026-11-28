# Array + - & | with an operand that is no Array and converts to none (an
# Integer, a String, nil): CRuby's TypeError when it runs, also where the
# value flows on into a block or another operator. The call was left untyped
# and the C did not build.
a = [1]
begin
  p((a - 2).then { |z| z })
rescue TypeError => e
  p e.class
end
begin
  p(4 / (a - 2))
rescue TypeError => e
  p e.class
end
begin
  p((a + "s").size)
rescue TypeError => e
  p e.class
end
begin
  p((a & nil).first)
rescue TypeError => e
  p e.class
end
p((a | [2]).size)
p(a - [1])
