# The default Object#<=> of a class with its own == answers 0 when == says so.
# The program also calls that == with a String (in code that never runs), which
# typed its parameter String alone: the arm the default <=> reaches was guarded
# on a String operand, and an object operand fell through to identity (nil).
class C
  def ==(other) = true
end
C.new == "" if ARGV.size > 99
p(C.new <=> C.new)
class D
  def ==(other) = false
end
p(D.new <=> D.new)
d = D.new
p(d <=> d)
