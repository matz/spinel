# `def_instance_delegators self, :m` in a method body: `self` there is the
# receiver the method runs on (a subclass that calls it), not the class whose
# body holds the method, which Forwardable's name would be; the form is left
# as written, and refused as a delegator with no literal accessor.
require "forwardable"
class Parent
  extend Forwardable
  def self.install
    def_instance_delegators self, :m
  end
  def self.m = :parent_m
end
class Child < Parent
  def self.m = :child_m
end
Child.install
p Child.new.m
