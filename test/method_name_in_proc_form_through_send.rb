# __method__ in a yielding method reached through `target.send(name, &block)`,
# where the call runs the method's proc form: the name is the one written.

class MethodCall
  def initialize(name) = @method_name = name

  def make_lambda
    lambda { |target, &block| target.send(@method_name, &block) }
  end
end

class Base
  def around_base
    yield
    :base
  end
end

class Rec < Base
  def around_save_1
    p __method__
    yield
  end

  def around_save_2
    r = __method__.to_s
    yield r
  end

  def around_base
    p __method__
    super { puts "in super" }
  end

  def self.around_cls
    p __method__
    yield
  end
end

r = Rec.new
MethodCall.new(:around_save_1).make_lambda.call(r) { puts "block 1" }
MethodCall.new(:around_save_2).make_lambda.call(r) { |n| p n }
p MethodCall.new(:around_base).make_lambda.call(r) { puts "unused" }
MethodCall.new(:around_cls).make_lambda.call(Rec) { puts "class block" }
r.around_save_1 { puts "direct" }
