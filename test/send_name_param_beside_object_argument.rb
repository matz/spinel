# A send whose name is an instance variable set from a constructor's
# parameter, the parameter handed a Symbol by one caller and an object of
# the program's by another. The object is no name (send would raise
# TypeError for it), so the name holds only the Symbols the program
# spells, and the send's arms are those methods, not every method the
# program defines: a module's included hook that extends its base is no
# arm, and the program compiles.

module Plugin
  def self.included(base)
    base.extend ClassMethods
  end

  module ClassMethods
    def hello = :hello
  end
end

class Host
  include Plugin
end

class MethodCall
  def initialize(name) = @name = name
  def make_lambda = lambda { |target, &block| target.send(@name, &block) }
end

class ObjectCall
  def initialize(obj, name) = (@obj = obj; @name = name)
  def make_lambda = lambda { |target, &block| @obj.send(@name, target, &block) }
end

def build(filter) = filter.is_a?(Symbol) ? MethodCall.new(filter) : ObjectCall.new(filter, :before)

class Audit
  def before(target) = "audit #{target.class}"
end

p Host.hello
p build(:hello).make_lambda.call(Host)
p build(Audit.new).make_lambda.call(Host.new)
begin
  Host.send(Audit.new)
rescue TypeError => e
  puts e.class
end
