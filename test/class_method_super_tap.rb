# super in a class's own tap, then, yield_self and the method_defined? family reaches the builtin
class Conf
  class << self
    attr_accessor :host
    def tap
      puts "tap"
      super
    end
    def then(&b)
      puts "then"
      super(&b)
    end
    def yield_self(&b)
      puts "ys"
      super
    end
    def public_method_defined?(name, inherit = true) = name == :ghost || super
    def private_method_defined?(name, *) = super && name != :hid
    def protected_method_defined?(name)
      r = super
      [name, r]
    end
  end
  def self.setup = tap { |c| c.host = "h" }
  def pub = 1
  private def pri = 2
  private def hid = 3
  protected def pro = 4
end
class Sub < Conf
  def sub = 1
end
p Conf.setup.host
p Conf.tap { |c| p c.name }
p Sub.tap { |c| c.host = "s" }.host, Conf.host
p Conf.then { |c| [c, 1] }, Sub.then { |c| c.name }
p Conf.yield_self { |c| c.name.size }
p Conf.public_method_defined?(:ghost), Conf.public_method_defined?(:pub), Conf.public_method_defined?(:pri)
p Sub.public_method_defined?(:sub), Conf.public_method_defined?(:sub), Sub.public_method_defined?(:pub)
p Conf.private_method_defined?(:pri), Conf.private_method_defined?(:hid), Conf.private_method_defined?(:pub)
p Conf.protected_method_defined?(:pro), Sub.protected_method_defined?(:pub)
