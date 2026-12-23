# A method_added that no ancestor of a class has leaves the class's eval
# Strings compiled, however its superclass is written.
class Unrelated
  def self.method_added(name) = puts("unrelated #{name}")
end

class StandardError
  def self.method_added(name)
    super
    puts "error #{name}"
  end
end

class Plain; end
Made = Struct.new(:a)
Defined = Data.define(:a)
Blank = Class.new
Sub = Class.new(Plain)
Same = Plain
module Ns
  Alias = Plain
end
class Mid < Plain; end
Second = Mid

class A < Made
  class_eval "def z = 1"
end
class B < Defined
  class_eval "def z = 2"
end
class C < Blank
  class_eval "def z = 3"
end
class D < Sub
  class_eval "def z = 4"
end
class E < Same
  class_eval "def z = 5"
end
class F < Ns::Alias
  class_eval "def z = 6"
end
class G < Second
  class_eval "def z = 7"
end
class H < Array
  class_eval "def z = 8"
end
class I < String
  class_eval "def z = 9"
end
class J < Object
  class_eval "def z = 10"
end
class K
  class_eval "def z = 11"
end

p A.instance_methods(false), B.instance_methods(false), C.instance_methods(false), D.instance_methods(false)
p E.instance_methods(false), F.instance_methods(false), G.instance_methods(false), H.instance_methods(false)
p I.instance_methods(false), J.instance_methods(false), K.instance_methods(false)
p K.new.z
