class Root
  def inherited_value = 99
end

class Parent < Root
end

class Child < Parent
  def value = :child
  def value=(n)
    @value = n + 1
  end
  def inherited_value = :child
end

child = Child.new
reader = child.method(:value)
writer = Child.instance_method(:value=)
inherited = child.method(:inherited_value)
p reader.super_method.nil?
p writer.super_method.nil?
p [reader].first.super_method.nil?
p inherited.super_method.call

class Parent
  attr_reader :value
  private :value
  attr_writer :value if ARGV.empty?
  attr_reader :inherited_value if ARGV.empty?
end

p writer.super_method.nil?
p writer.super_method.bind_call(child, 42) if ARGV.empty?
p reader.super_method.call
p [reader].first.super_method.call
p inherited.super_method.owner
