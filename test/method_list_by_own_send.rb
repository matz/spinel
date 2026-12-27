# a class's own send, made by an alias or define_method, answers a method list's name
class Mine
  def mine(*) = :custom
  alias send mine
  define_method(:public_send) { |*a| a }
end
p Mine.new.send(:methods), Mine.new.public_send(:instance_methods)
