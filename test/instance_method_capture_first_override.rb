class Parent
  def m = :parent
end
class Child < Parent
end

klass = ARGV.empty? ? Child : Parent
capture = -> { klass.instance_method(:m) }
before = capture.call
p before.owner
p klass.instance_method(:m).bind_call(Child.new)
class Child
  if ARGV.empty?
    def m = :child
  end
end
p capture.call.owner
p klass.instance_method(:m).bind_call(Child.new)
p before.bind_call(Child.new)
p capture.call.bind_call(Child.new)

class Other < Parent
end
k = ARGV.empty? ? Other : Parent
p k.instance_method(:m).owner
class Other
  unless ARGV.empty?
    def m = :skipped
  end
end
held = k.instance_method(:m)
p held.owner, held.bind_call(Other.new)
