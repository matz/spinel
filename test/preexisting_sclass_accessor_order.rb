class A
  class << self; attr_accessor :label; end
  def self.label = "A method"
end
class B
  def self.label = "B method"
  class << self; attr_accessor :label; end
end
module Ext; def label = "Ext"; end
class C
  extend Ext
  class << self; attr_accessor :label; end
end
module Pre; def label = "Pre"; end
class D
  class << self; attr_accessor :label; end
  singleton_class.prepend(Pre)
end
A.label = "a"; B.label = "b"; C.label = "c"; D.label = "d"
[A, B, C, D].each { |k| p k.label }
p A.label, B.label, C.label, D.label
