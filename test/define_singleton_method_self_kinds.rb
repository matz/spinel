# define_singleton_method on self: a class takes the method, a frozen object raises FrozenError, and a method of an
# object that calls it builds where nothing runs it, and gives its class no method.
module Maker
  def make(name)
    define_singleton_method(name) { "#{name} of #{self}" }
    nil
  end
end
class Host
  extend Maker
  make :a
  def self.also(name)
    define_singleton_method(name) { name }
    nil
  end
  class << self
    def third(name)
      define_singleton_method(name) { [name] }
      nil
    end
  end
  also :b
  third :c
end
p Host.a, Host.b, Host.c

class Cold
  def initialize(v) = @v = v
  def inspect = "#<Cold #{@v}>"
  def mark = define_singleton_method(:marked) { true }
  def mark_unused
    define_singleton_method(:marked) { true }
    :after
  end
end
p Cold.new(1)
p Cold.respond_to?(:marked), Cold.new(2).respond_to?(:marked), Cold.singleton_methods
[:mark, :mark_unused].each do |m|
  p Cold.new(3).freeze.send(m)
rescue FrozenError => e
  puts e.message
end
