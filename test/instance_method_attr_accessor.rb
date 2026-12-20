# K.instance_method(:x) of a name an attr_* declares, with no def of it: the
# UnboundMethod answers its name, owner, arity, parameters, inspect and
# source_location, and binds to an instance. A Method of the accessor
# renders the receiver's class ahead of the owner, as unbind does its name.
module M
  attr_reader :q
end
class D
  include M
  attr_accessor :y
end
class E < D
end
d = D.new
d.y = 3
u = D.instance_method(:y)
p u, u.name, u.owner, u.arity, u.parameters, u.source_location
p u.bind(d).call
w = D.instance_method(:y=)
p w, w.arity, w.parameters
w.bind(d).call(7)
p d.y
p D.instance_method(:y).bind_call(d)
p E.instance_method(:y), E.instance_method(:q), D.instance_method(:q).owner
p d.method(:y).unbind, d.method(:y=).unbind.name
p D.new.method(:q), E.new.method(:y), E.new.method(:q)
