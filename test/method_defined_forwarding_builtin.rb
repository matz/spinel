class Sequence < Array
  protected def length = 4
  def size = 5
end
class Child < Sequence
  private :length unless ARGV.empty?
  private :size unless ARGV.empty?
end
name = :length
p Child.protected_method_defined?(name, true)
class Sequence
  remove_method :length
  undef_method :size
end
p Child.public_method_defined?(name, true)
p Child.private_method_defined?(name, false)
p Child.public_method_defined?(:length)
name = :size
p Child.public_method_defined?(name, true)
p Child.private_method_defined?(name, false)
