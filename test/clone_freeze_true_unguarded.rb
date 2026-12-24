class Child; def setd; @d = 1; end; end
c = Child.new
d = c.clone(freeze: true)
begin; d.setd; p :no_error; rescue => e; p e.class; end
