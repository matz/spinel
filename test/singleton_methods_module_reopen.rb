# Methods a program adds to Module or Class are no class's singleton methods.
module Helpers
  def helped = 4
end
class Module
  include Helpers
  def zzz = 1
end
class Class
  def ccc = 2
end

class K
  def self.own = 1
end
module Mo
  def self.m = 1
end

p K.singleton_methods, K.singleton_methods(false), K.methods(false)
p Mo.singleton_methods
p [K, Mo][ARGV.size].singleton_methods
p K.zzz, K.ccc, Mo.zzz, K.helped

class Own
  def self.zzz = :mine
end
p Own.singleton_methods
