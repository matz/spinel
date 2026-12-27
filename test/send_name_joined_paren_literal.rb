# A send's name joined from a String and a literal in parentheses
# (`s << (log; "qux")`) is a name no literal spells: the program's
# methods are arms of the send.
class T
  def bazqux = 2
  def foobar = 3
end
s = +"baz"
b = [("a".dup; s << (Object.new; "qux"))]
p T.new.public_send(("a".dup; b[("a".dup; 0)]))
t = (Object.new; "foo") + +"bar"
p T.new.send(t)
