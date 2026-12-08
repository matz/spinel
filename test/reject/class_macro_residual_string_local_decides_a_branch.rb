# spinel: reject-define-method-name
# A method of the program's appends to the String local, in a statement
# left to run as written; the statement modifier's condition then reads
# it. The run must not decide the condition on the bytes it held before
# (CRuby defines no method): the define_method under it is refused.
class Reg
  def self.add(c) = c << "z"
end
class Foo
  def self.mk(n, t)
    s = "#{t}"
    Reg.add(s)
    if s == "ab"
      define_method(n) { s }
    end
  end
  mk :x, "ab"
end
p Foo.instance_methods(false)
