# An object's own define_singleton_method from a module that its class includes
module Maker
  def define_singleton_method(name, &b) = [name, b.call]
end
class Includes
  include Maker
  def run = define_singleton_method(:to_s) { 7 }
end
p Includes.new.run
