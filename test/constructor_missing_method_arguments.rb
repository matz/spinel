begin
  Math.new(puts :math)
rescue => e
  p e.class
end
begin
  Enumerable.new(puts :enumerable)
rescue => e
  p e.class
end
begin
  MissingConstructor.new(puts :unreachable)
rescue => e
  p e.class
end
begin
  MissingConstructor::Math.new(puts :unreachable)
rescue => e
  p e.class
end
begin
  MissingConstructor::String.new(puts :unreachable)
rescue => e
  p e.class, e.message
end
begin
  MissingConstructor::Array::Math.new(puts(:unreachable), &(puts :block; nil))
rescue => e
  p e.class, e.message
end
begin
  MissingConstructor::Errno::ENOENT.new(puts(:unreachable), &(puts :block; nil))
rescue => e
  p e.class, e.message
end
module AliasScope
  Thread = ::Thread
end
p AliasScope::Thread::Queue
p AliasScope::Thread::Queue.new.size
Root = Object
p Root::Array.new(1)
p Root::Thread::Queue
p Root::Errno::ENOENT
class ConstructorTarget
end
begin
  MissingConstructor::ConstructorTarget.new(puts :unreachable)
rescue => e
  p e.class, e.message
end
