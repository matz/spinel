# A throw or raise as the last statement of a parenthesized operand leaves
# the call it is an argument of, after the operands before it and the
# statements before it in the parentheses have run.

p catch(:z) { 1 + (nil; throw(:z, 3)) }
p catch(:z) { 1 + (throw(:z, 4)) }
p catch(:z) { 1 + (Object.new; throw(:z, 5)) }
p catch(:z) { 1.0 + (nil; throw(:z, 6)) }
p catch(:z) { "a" + (nil; throw(:z, "b")) }
p catch(:z) { [1, (puts "a"; throw(:z, 7)), puts("b")] }
p catch(:z) { [1].push((puts "p"; throw(:z, 8))) }

x = 5
p catch(:z) { x + (x += 1; throw(:z, x)) }

p((1 + (raise "x") rescue 9))
p((1 + (nil; raise "x") rescue 10))
p((1.0 + (nil; (raise "x")) rescue 11))

class OwnRaise
  def raise(msg)
    msg.size
  end

  def run
    1 + (nil; raise "abc")
  end
end
p OwnRaise.new.run
