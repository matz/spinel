# A class macro whose define_method keeps the macro's argument, in a program
# where a send by a name known only at run time might call the macro: through
# a method_missing that hands its name on, any name may arrive. The macro
# calls the program writes work as they do without the send. (It was refused.)
class Base
  def self.default_options(opts)
    define_method(:default_options) { super().merge(opts) }
  end

  def self.default_reaction(name)
    alias_method(:react, name)
  end

  def self.raises(error)
    define_method(:error_class) { error }
  end

  def default_options = { b: 1 }
  def react = :none
  def deny = :deny
  raises ArgumentError
end

class Mid < Base
  default_options a: 1
  default_reaction :deny
end

class Sub < Mid
  default_options c: 1
  raises IndexError
end

class Proxy
  def initialize(target) = @target = target
  def method_missing(name, *args, &blk) = @target.__send__(name, *args, &blk)
  def respond_to_missing?(*) = true
end

class Ext
  def hook(*args) = p(args)
end

def invoke(list, name, *args)
  list.each { |e| e.send(name, *args) if e.respond_to?(name) }
end

invoke([Ext.new, 3], "ho#{:ok}".to_sym, 1, 2)
[Base, Mid, Sub].each do |k|
  x = k.new
  p x.default_options, x.react, x.error_class
end
p Proxy.new(Sub).name

# A send that does reach the macro defines the method or raises (it has no one
# environment to keep): it does not go by in silence.
def call(list, name, arg)
  list.each { |e| e.send(name, arg) if e.respond_to?(name) }
end

got = begin
  call([Proxy.new(Mid)], "default_op#{:tions}".to_sym, { d: 1 })
  Mid.new.default_options
rescue NotImplementedError
  :raised
end
p [{ b: 1, d: 1 }, :raised].include?(got)
