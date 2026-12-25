# a program's own const_get answers the call
class Base; X = :base; end
class Own < Base
  def self.const_get(name) = :custom
  def a = self.class.const_get(:X)
  def self.b = const_get(:X)
  def self.c = self.const_get(:X)
end
p Own.new.a, Own.b, Own.c
