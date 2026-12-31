# A method_missing defined under an `if` that hands its name on takes the
# names the program's calls give it, as one defined outright does. It took
# every name the program spells, the macros of the class it stands for among
# them, and the program was refused at the macro's define_method.
class Base
  def self.default_options(opts)
    define_method(:default_options) { super().merge(opts) }
  end

  def default_options = { b: 1 }
  attr_reader :options

  def initialize(opts = {})
    @options = default_options.merge(opts)
  end
end

class Mid < Base
  default_options a: 1
end

class Sub < Mid
  default_options c: 1
end

class Proxy
  def initialize(target) = @target = target

  if ARGV.empty?
    def method_missing(name, *args, &blk) = @target.__send__(name, *args, &blk)
  else
    def method_missing(name, *args, &blk) = nil
  end

  def respond_to_missing?(*) = true
end

p Proxy.new(Sub).name
p Proxy.new(ARGV.empty? ? Sub : [1]).name
Proxy.new([1, 2]).each { |v| p v }
p Sub.new.options
