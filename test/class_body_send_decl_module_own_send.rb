# A reopened Module or Class gives every class body its own send: a class body's
# send(:attr_accessor, ...) runs that method, so no accessor is defined
class Module
  def send(*a) = (puts "Module#send #{a.first}"; nil)
  def public_send(*a) = (puts "Module#public_send #{a.first}"; nil)
end
class A
  send(:attr_accessor, :v)
  public_send(:attr_reader, :w)
  __send__(:attr_writer, :x)
end
p A.method_defined?(:v), A.method_defined?(:w), A.method_defined?(:x=)
