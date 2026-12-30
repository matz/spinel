require_relative "methodid"
item = MethodId.new
item.level = 7
p item.level, item.result
begin
  MethodId::Sealed.new
rescue TypeError => e
  p e.class
end
