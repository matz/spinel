# An attr_* call in an inherited class method that a subclass body calls
# defines the accessors on that subclass alone: its subclass and the
# superclass that holds the method own none of them.
class Base
  def self.cp
    attr_accessor(:path)
  end

  def self.rd
    attr_reader(:name)
    attr_writer(:size)
  end
end

class A < Base
  cp
end

class A2 < A; end

p A.instance_methods(false).sort
p A2.instance_methods(false).sort
p Base.instance_methods(false).sort
p A2.instance_method(:path).owner, A2.instance_method(:path=).owner
p A2.public_method_defined?(:path), Base.method_defined?(:path)
p A2.new.respond_to?(:path), Base.new.respond_to?(:path)
o = A2.new
o.path = 3
p o.path

class B < Base
  rd
end

class B2 < B
  def name = 2
end

class B3 < B2; end

p B.instance_methods(false).sort
p B2.instance_methods(false).sort
p B3.instance_methods(false).sort
p B3.instance_method(:name).owner, B3.instance_method(:size=).owner, B3.new.name
