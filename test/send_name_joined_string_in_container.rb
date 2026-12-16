# A send's name read out of a container that holds a String joined at run
# time (`"foo" + "bar"`, `<<`, `concat`) is a name no literal spells: the
# send takes the arms of a computed name, not the literals alone, which had
# no `foobar` and raised NoMethodError.
class T
  def foobar = 1
  def bazqux = 2
  def other = 3
end
a = ["foo" + "bar"]
p T.new.send(a[0])
s = +"baz"
b = [s << "qux"]
p T.new.public_send(b[0])
c = [+"oth"]
c[0].concat("er")
p T.new.__send__(c[0])
p [:other].size
