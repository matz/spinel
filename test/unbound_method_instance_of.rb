module Tag
end

class UnboundMethod
  include Tag
end

class Base
  def a = 1
end

class Sub < Base
  def a = super + 1
end

m = Sub.new.method(:a)
um = Sub.instance_method(:a)
ub = m.unbind
bm = um.bind(Sub.new)

p m.instance_of?(Method)
p m.instance_of?(UnboundMethod)
p um.instance_of?(Method)
p um.instance_of?(UnboundMethod)
p ub.instance_of?(Method)
p ub.instance_of?(UnboundMethod)
p bm.instance_of?(Method)
p bm.instance_of?(UnboundMethod)

p m.is_a?(Method)
p m.is_a?(UnboundMethod)
p um.is_a?(Method)
p um.is_a?(UnboundMethod)
p um.kind_of?(UnboundMethod)
p um.is_a?(Object)
p um.is_a?(Kernel)
p um.is_a?(BasicObject)
p um.instance_of?(Object)
p um.is_a?(String)

p Method === m
p Method === um
p UnboundMethod === m
p UnboundMethod === um

p(um.instance_of?(UnboundMethod) ? :yes : :no)
p(um.instance_of?(Method) ? :yes : :no)
p(um.is_a?(UnboundMethod) ? :yes : :no)
p(um.is_a?(Method) ? :yes : :no)

p(case um
  when Method then :method
  when UnboundMethod then :unbound
  else :other
  end)

p(case um
  in Method then :method
  in UnboundMethod then :unbound
  else :other
  end)

dyn = (1 == 1) ? um : m
p [dyn.class, dyn.instance_of?(Method), dyn.instance_of?(UnboundMethod), dyn.is_a?(Method), dyn.is_a?(UnboundMethod)]

k_m = Method
k_u = UnboundMethod
p [m.instance_of?(k_m), m.instance_of?(k_u), m.is_a?(k_m), m.is_a?(k_u)]
p [um.instance_of?(k_m), um.instance_of?(k_u), um.is_a?(k_m), um.is_a?(k_u)]

[m, um, ub, bm].each do |x|
  r = case x
      when Method then :method
      when UnboundMethod then :unbound
      else :other
      end
  p [x.class, x.instance_of?(Method), x.instance_of?(UnboundMethod), x.instance_of?(k_m), x.instance_of?(k_u), x.is_a?(Method), x.is_a?(UnboundMethod), r]
end

sm = m.super_method
sum = um.super_method
nil_m = Base.new.method(:a).super_method
nil_um = Base.instance_method(:a).super_method
p [sm.class, sm.instance_of?(Method), sm.instance_of?(UnboundMethod)]
p [sum.class, sum.instance_of?(Method), sum.instance_of?(UnboundMethod)]
p [nil_m.class, nil_m.instance_of?(Method), nil_m.instance_of?(UnboundMethod), nil_m.instance_of?(NilClass)]
p [nil_um.class, nil_um.instance_of?(Method), nil_um.instance_of?(UnboundMethod), nil_um.instance_of?(NilClass)]

p [m.is_a?(Tag), um.is_a?(Tag), Tag === m, Tag === um]
p(case m when Tag then :tag else :no end)
p(case um when Tag then :tag else :no end)

p(case [um]
  in [Method] then :m
  in [UnboundMethod] then :um
  else :no
  end)
p(case [m]
  in [Method] then :m
  in [UnboundMethod] then :um
  else :no
  end)
p(case { a: um }
  in { a: Method } then :m
  in { a: UnboundMethod } then :um
  else :no
  end)
p(case { a: m }
  in { a: Method } then :m
  in { a: UnboundMethod } then :um
  else :no
  end)

def classify(x)
  [
    x.class,
    x.instance_of?(Method),
    x.instance_of?(UnboundMethod),
    x.is_a?(Method),
    x.is_a?(UnboundMethod),
    Method === x,
    UnboundMethod === x,
    case x
    when Method then :method
    when UnboundMethod then :unbound
    else :other
    end
  ]
end

p classify(m)
p classify(um)
p classify(ub)
p classify(bm)
p classify(nil)
