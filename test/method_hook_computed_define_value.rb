# A define_method by a computed name in a method hook, where its value is used,
# in a block, and in a hook made by an alias
class Value
  def self.method_added(n)
    return if n.start_with?("w_")
    x = define_method("w_#{n}") {}
    p x
  end
  def w_skipped = 1
  p :value
end

class Hidden
  def self.method_added(n)
    return if n.start_with?("w_")
    private define_method("w_#{n}") {}
  end
  def w_skipped = 1
  p :hidden
end

class Evald
  def self.method_added(n)
    return if n.start_with?("w_")
    class_eval { define_method("w_#{n}") {} }
  end
  def w_skipped = 1
  p :evald
end

class Threaded
  def self.method_added(n)
    return if n.start_with?("w_")
    Thread.new { define_method("w_#{n}") {} }.join
  end
  def w_skipped = 1
  p :threaded
end

class Aliased
  def self.hook(n)
    return if n.start_with?("w_")
    define_method("w_#{n}") {}
  end
  class << self
    alias method_added hook
  end
  def w_skipped = 1
  p :aliased
end

# the arguments run before the call raises
class Arguments
  def self.method_added(n)
    return if n.start_with?("w_")
    x = define_method((puts "name"; "w_#{n}"), (puts "body"; nil)) {}
    p x
  end
  def w_skipped = 1
  begin
    def z = 1
  rescue NotImplementedError, TypeError
    puts "not defined"
  end
end

# a statement whose second argument the compiler does not build is deferred whole
class Unbound
  def self.method_added(n)
    return if ARGV.empty?
    define_method("w_#{n}", instance_method(n))
    define_method("v_#{n}", self.class.instance_method(:to_s))
    define_method("u_#{n}", Unbound.public_instance_method(n))
    [1, 2].each { |i| self.define_method("t_#{n}#{i}") { i } }
  end
  p :unbound
  def a = 1
  p :after
end
