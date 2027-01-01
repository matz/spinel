# The value of a def under an `if` is the method's name where the program
# reads it, and a send by that name hands the method_missing any name.
class Proxy
  def initialize(target) = @target = target

  NAME = if ARGV.empty?
    def method_missing(name, *args, &blk) = @target.__send__(name, *args, &blk)
  end

  def respond_to_missing?(*) = true
end

class Target
  def zed = "zed"
  def zod(x) = x
end

x = Proxy.new(Target.new)
p Proxy::NAME
p x.send(Proxy::NAME, [:zed, :zod][ARGV.size])
p x.zod(3)
