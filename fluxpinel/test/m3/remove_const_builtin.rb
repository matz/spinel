# Module#remove_const of a builtin class or module
old = RuntimeError
p Object.send(:remove_const, :RuntimeError)
p Object.const_defined?(:RuntimeError), defined?(RuntimeError), Object.constants.include?(:RuntimeError)
begin
  RuntimeError
rescue NameError => e
  p e.class, e.name
end
begin
  Object.send(:remove_const, :RuntimeError)
rescue NameError => e
  p e.message
end

# the class works on, and a raise with a String makes it
begin
  raise "boom"
rescue => e
  p e.class, e.class.equal?(old), e.message
end

# another class under the name, then the builtin one again
class Better < StandardError; end
Object.const_set(:RuntimeError, Better)
p RuntimeError, Object.const_get(:RuntimeError)
p Object.send(:remove_const, :RuntimeError), Object.const_defined?(:RuntimeError)
Object.const_set(:RuntimeError, old)
p RuntimeError, RuntimeError.equal?(old), RuntimeError.name, Object.constants.count(:RuntimeError)

# a class statement makes a new class
Object.send(:remove_const, :Comparable)
module Comparable
  def self.mine = :mine
end
p Comparable.mine, 3.clamp(1, 2)

# nested in a builtin class
p Thread.send(:remove_const, :Queue), Thread.constants.include?(:Queue), Queue.name
begin
  Thread::Queue
rescue NameError => e
  p e.message
end

begin
  Object.send(:remove_const, :NoSuchConst)
rescue NameError => e
  p e.message
end
