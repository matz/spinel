# const_get with a name known only at run time reads a path to a value
# constant ("Outer::LIMIT") as it reads one to a class, on Object and on a
# module of the program, and const_defined? answers it the same way.
module Outer
  LIMIT = 10
  class Inner
    MAX = 3
    NAMES = %w[a b]
  end
end
Outer::EXTRA = "x"
module Plain
  ONE = 1
end
def t
  p yield
rescue NameError => e
  p [e.class, e.message]
end
names = ["Outer::LIMIT", "Outer::Inner::MAX", "Outer::Inner", "Outer::EXTRA", "Outer::Inner::NAMES", "Plain::ONE", "Outer::NOPE"]
names.each { |s| t { Object.const_get(s) } }
names.each { |s| t { Outer.const_get(s) } }
names.each { |s| t { Object.const_defined?(s) } }
k = "ONE"
t { Plain.const_get(k) }
t { Plain.const_get("Plain::" + k) }
t { Object.const_get("Outer::Inner::MAX") + Outer.const_get(["LIMIT"].first) }
