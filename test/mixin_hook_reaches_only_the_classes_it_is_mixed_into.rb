# A module's included / extended / prepended hook is handed each class that
# mixes the module in: such a class reached only through the hook (base.new)
# keeps its methods, while a class nothing builds or names stays out, as it
# does in a program with no hook. A const_missing that hands its name to
# const_get, and a hook that only raises (Stubbed, mixed in nowhere), reach
# nothing of their own.
REG = []

module ByInclude
  def self.included(base) = REG << base.new
end

module ByExtend
  def self.extended(base) = REG << base.new
end

module ByPrepend
  def self.prepended(base) = REG << base.new
  def greet = "prepended #{super}"
end

# (a class method the hook's base.class_eval defines, asked through self.class)
module Escaping
  def self.included(base)
    base.class_eval do
      @escape = true
      def self.escape = @escape
      def self.escape? = !!escape
    end
  end
  def render = self.class.escape? ? "escaped" : "raw"
end

class Renderer
  include Escaping
end

module Stubbed
  def self.included(base) = raise(NotImplementedError, "never runs")
end

class Built
  include ByInclude
  def greet = "included"
end

class Extended
  extend ByExtend
  def greet = "extended"
end

class Prepended
  prepend ByPrepend
  def greet = "plain"
end

class Never
  def greet = "never #{object_id}"
end

class Fwd < BasicObject
  def self.const_missing(n) = ::Object.const_get(n)
  def self.find = Built
end

REG.each { |o| puts o.greet }
puts Fwd.find.new.greet
puts Renderer.new.render
