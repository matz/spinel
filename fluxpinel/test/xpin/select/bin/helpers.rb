# A program whose compiled class methods run the block of a file that the
# interpreter runs (plugins/helpers.rb) with class_eval, module_eval,
# class_exec and instance_exec. A def in the block of a class_eval is an
# instance method of the class. A def in the block of an instance_exec is
# a singleton method of the receiver.
class Base
  def self.helpers(&block) = class_eval(&block)
  def self.helpers_exec(n, &block) = class_exec(n, &block)
  def self.on(o, &block) = o.instance_exec(&block)

  def self.get(path, &block)
    @routes ||= {}
    @routes[path] = block
  end

  def self.call(path) = new.instance_exec(&@routes[path])

  def title = "base"
end

module Tools
  def self.helpers(&block) = module_eval(&block)
end

class Page < Base
end

# The receiver of the class_eval is a variable. The calls below give the
# compiler the types of the variable: a class, and a class or an object.
class Var
  def self.run(k, b) = k.class_eval(&b)

  def self.either(k, b)
    if k.is_a?(Module) then k.class_eval(&b) else k.instance_eval(&b) end
  end
end

class Base
  def self.through(&block) = Var.run(self, block)
  def self.either(o, &block) = Var.either(o, block)
end

Base.through { 1 }
Base.either(Page) { 1 }
Base.either(Page.new) { 1 }

load File.join(__dir__, "../plugins", "#{ARGV[0]}.rb")
