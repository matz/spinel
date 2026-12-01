# `def_instance_delegators self, :m` in a block (a class_eval's, which
# rebinds self to another class): self there is not the class whose body
# holds the block, so the form is left as written and refused.
require "forwardable"
class Child
  def self.m = :child_m
end
class Parent
  extend Forwardable
  def self.m = :parent_m
  Child.extend Forwardable
  Child.class_eval do
    def_instance_delegators self, :m
  end
end
p Child.new.m
