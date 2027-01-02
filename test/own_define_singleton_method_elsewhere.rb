# An own define_singleton_method of a sibling class, or of a class's singleton alone, is not an instance's here
class Base; end
class Sibling < Base
  def define_singleton_method(name, &b) = [name, b.call]
  def run = define_singleton_method(:x) { 3 }
end
p Sibling.new.run
module Maker
  def define_singleton_method(name, &b) = [name, b.call]
end
class OnClass
  class << self
    include Maker
  end
  p define_singleton_method(:v) { 1 }
end
class Plain < Base
  def install(go) = go ? define_singleton_method(:value) { 7 } : :none
end
p Plain.new.install(false)
