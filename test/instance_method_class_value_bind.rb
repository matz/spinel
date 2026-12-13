# bind on an UnboundMethod an instance variable's class made: `@klass` at the
# top level is a boxed class value, so `@klass.instance_method(:m)` is a
# boxed UnboundMethod, whose bind dispatches on the method it holds. A boxed
# argument is tested against the method's class at run time (TypeError for
# another object), and a method a module gives a class nothing instantiates
# (its copy is never emitted) is still a capture the switch can make.
module Extra
  def extra = :cheese
end
class A
  include Extra
  def x = :a
  def twice(n) = yield(n) * 2
end
class B < A; end
class C; def x = :c; end
class Unused
  include Extra
end

@klass = A
@obj = @klass.new
m = @klass.instance_method(:x)
p m.bind(@obj).call
p m.bind(B.new).call
p @klass.instance_method(:extra).bind(@obj).call
p @klass.instance_method(:twice).bind(@obj).call(3) { |v| v + 1 }
[C.new, 3, nil].each do |o|
  begin
    m.bind(o)
  rescue TypeError => e
    puts e.message
  end
end
