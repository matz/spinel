# The same as forward_super_initialize_unknown_mixin.rb, with the position the
# record cannot read made by a class that includes IO::WaitReadable by its
# path, as openssl's SSLErrorWaitReadable does: the record read the path by
# its last name, which names no builtin module, and every module `super`
# in the program then had a position it could not read.
class ReadAgain < StandardError; include IO::WaitReadable; end
module API
  def initialize(attributes = {})
    assign_attributes(attributes) if attributes
    super()
  end
  def assign_attributes(h) = h.each { |k, v| public_send("#{k}=", v) }
end
module Attributes
  module ClassMethods
    def _default_attributes = @defaults ||= { "name" => nil }
  end
  def self.included(base) = base.extend(ClassMethods)
  def initialize(...) # :nodoc:
    @attributes = self.class._default_attributes.dup
    super
  end
  def attributes = @attributes
end
class Person; end
class Person; include API
  end;
class Person; include Attributes
  end;
class Person
  attr_accessor :name, :age
end
pe = Person.new(name: "alice", age: 30)
p pe.name, pe.age, pe.attributes, Person.new.name
