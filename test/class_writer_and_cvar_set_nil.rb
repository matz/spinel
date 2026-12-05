# A class method writer called as a statement with nil after an Integer
# (`K.x = nil`, also as the last statement of a method whose value is
# not used), and class_variable_set with nil on an Integer or Float
# class variable: the variable holds nil, and later reads return nil
class Klass
  def self.setting = @setting

  def self.setting=(value)
    @setting = value
  end
end

Klass.setting = 1
p Klass.setting
Klass.setting = nil
p Klass.setting

class F
  def self.r = @r
  def self.r=(v); @r = v; end
end
F.r = 1.5
F.r = nil
p F.r

class Base
  @@level = 1
  @@ratio = 1.5
  def self.level = @@level
  def self.ratio = @@ratio

  def self.level=(val)
    @@level = val
  end
end

Base.level = 2
Base.class_variable_set(:@@level, nil)
p Base.level
p Base.class_variable_get(:@@level)
Base.level = nil
p Base.level
Base.class_variable_set("@@level", 5)
p Base.level
Base.class_variable_set(:@@ratio, nil)
p Base.ratio

class C
  @@n = 1
  def self.n = @@n
  def self.reset = class_variable_set(:@@n, nil)
end
C.reset
p C.n

class K
  @@x = 0
  def self.x = @@x

  def self.x=(v)
    @@x = v
  end

  def self.clear
    K.x = nil
  end
end
K.x = 1
K.clear
p K.x
