# A call method_missing answered takes the next call of a chain as a
# variable holding its value does: the receiver's classes, not a raise.
class C
  def method_missing(name, *args)
    return self if name == :foo
    return 42 if name == :num
    super
  end
end
p C.new.foo.foo.class
p C.new.foo.foo.foo.class
p C.new.foo.num + 1
c = C.new
p c.foo.foo.class
begin
  C.new.foo.bar
rescue NoMethodError => e
  p e.message
end
