# Capture sees the live definition. A saved UnboundMethod keeps that body.
class A
  def m = :parent
end
class B < A
end
k = ARGV.empty? ? B : A
capture = -> { k.instance_method(:m) }
saved = capture.call
p saved.owner
class B
  undef_method :m
end
begin
  p capture.call.owner
rescue NameError => e
  p e.name, e.receiver
end
begin
  p k.instance_method(:m).owner
rescue NameError => e
  p e.name, e.receiver
end
class B
  def m = :child
end
own = capture.call
p own.owner
class B
  remove_method :m
end
p capture.call.owner
p saved.bind_call(B.new), own.bind_call(B.new), capture.call.bind_call(B.new)
