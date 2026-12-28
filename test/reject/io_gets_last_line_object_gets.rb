# Object's gets beside a StringIO's: a test of the class does not tell which one
# answers, so whether $_ is set is not known.
require 'stringio'
class Object
  def gets(*) = "obj"
end
class Plain; end
def m(io)
  $_ = "before"
  v = io.gets
  p [v, $_]
end
m(StringIO.new("a\n"))
m(Plain.new)
m(3)
