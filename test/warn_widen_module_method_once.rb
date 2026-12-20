# A module's instance method is compiled once for each class that includes
# it, and --warn-widen warns about its widened return once, at the def (the
# Makefile's infer-test counts the warnings).
module Picker
  def pick(n)
    n > 1 ? 1 : "a"
  end

  def run
    pick(2)
  end
end

class A
  include Picker
end

class B
  include Picker
end

class C
  include Picker
end

p A.new.run
p B.new.run
p C.new.run
