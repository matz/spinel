def target
  p :receiver
  proc { |a| p a }
end
target.call(**(p(:keys); {k: 1}), &(p(:effect); nil))

pr = proc { |a| p a }
h = {k: 1}
pr.call(**h, &(h.clear; nil))
p h

pr = proc { |a| p a }
pr.call(**(p(:args); {}), &(p(:effect); nil))
