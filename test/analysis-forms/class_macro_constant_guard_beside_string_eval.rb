# A class-body macro's guard reads a constant the program writes once, in a
# program that also holds an eval or instance_eval of a String. Spinel
# refuses those where a call may run them (here no call does), so they write
# no constant, and the guard is decided where the macro runs.
RESERVED = %w[@type @id].freeze
LIMITS = { path: 1 }.freeze

class Context
  def initialize = @n = 0
end

class Parser
  def initialize(ctx) = @ctx = ctx
  def eval_text(code) = @ctx.instance_eval(code)
  def eval_at(code, file, line) = @ctx.instance_eval(code, file, line)
  def eval_sent(code) = @ctx.send(:instance_eval, code)
  def eval_public(code) = @ctx.public_send(:instance_eval, code)
  def eval_top(code) = eval(code)
end

class Base
  def self.param(name)
    attr_accessor(name) unless RESERVED.include?(name.to_s)
  end

  def self.limited(name)
    attr_reader(name) if LIMITS.key?(name)
  end
end

class C < Base
  param :path
  param :@type
  param :label
  limited :path
  limited :other
end

c = C.new
c.path = "/tmp"
c.label = "x"
p c.path, c.label
p C.instance_methods(false).sort
p C.method_defined?(:other), C.method_defined?(:@type)
