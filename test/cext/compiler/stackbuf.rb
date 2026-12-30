require_relative "stackbuf"
p StackBuf.build(false)
begin
  StackBuf.build(true)
rescue ArgumentError => e
  p e.class
end
