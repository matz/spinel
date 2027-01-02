# The instance variables of a class written as the receiver, by a name the run gives
class Config
  @level = 1
  def self.level = @level
end
module Outer
  class Inner
    @items = [2]
  end
end
%w[level other].each do |n|
  p Config.instance_variable_get("@#{n}"), Config.instance_variable_defined?("@#{n}")
  p Config.instance_variable_set("@#{n}", n * 2)
end
p Config.level, Config.instance_variable_get(:@other), Config.singleton_methods
name = "@items"
Outer::Inner.instance_variable_get(name) << 3
p Outer::Inner.instance_variable_get(name)
begin
  Config.instance_variable_get(name.delete("@"))
rescue NameError => e
  puts e.message
end

# The class that inherited is handed, also in a block
class Base
  def self.inherited(klass)
    super
    copied.each { |iv| klass.instance_variable_set(iv, instance_variable_get(iv).dup) }
  end
  def self.copied = %i[@fields @title]
  @fields = []
  @title = "base"
  def self.field(name) = @fields << name
  class << self
    attr_reader :fields, :title
  end
end
class First < Base
  field :x
end
class Second < First
  @title = "second"
  field :y
end
p Base.fields, First.fields, Second.fields, First.title, Second.title

# self.class in an instance method
class Limited
  @limit = 3
  def read(name) = self.class.instance_variable_get("@#{name}")
end
class Wider < Limited
  @limit = 9
end
p Limited.new.read("limit"), Wider.new.read(:limit), Wider.new.read(:none)
