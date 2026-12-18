$VERBOSE = nil
class Object; private :respond_to?; end
begin
  raise "x"
rescue => e
  p $!.respond_to?(:to_s)
  p e.respond_to?(:message)
end
