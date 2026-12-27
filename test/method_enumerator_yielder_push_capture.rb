# A Method captured on the yielder Enumerator.new hands its block is the
# Yielder's: << pushes the value and answers the yielder, yield and call
# push their arguments.
e = Enumerator.new do |y|
  y << "a"
  m = y.method(:<<)
  r = m.call("b")
  p r.equal?(y)
  y.method(:yield).call("c")
  [1].each { y.method(:<<).call("d") }
end
p e.to_a
p e.next
n = Enumerator.new { |y| y.method(:<<).call(1).method(:<<).call(2) }
p n.take(2)
