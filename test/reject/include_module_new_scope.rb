# A class method that includes a module made from its arguments is refused where
# its statement would mean something else in the calling class's body: it reads
# the method's name, or, from another module, a constant, a class variable or
# Module.nesting. A `class << self` has constants of its own too. So is one that
# the program takes away before the call.
# spinel: reject-subclass: block that captures outer locals
module Macros
  PREFIX = :macro
  @@kind = :macro
  def with_const(name)
    include(Module.new do
      attr_reader name
      def value = PREFIX
    end)
  end
  def with_cvar(name) = include(Module.new { define_method(name) { @@kind } })
  def with_cvar_def(name)
    include(Module.new do
      attr_reader name
      def kind = @@kind
    end)
  end
  def with_nesting(name) = include(Module.new { p Module.nesting; attr_reader name })
end
class User
  PREFIX = :user
  @@kind = :user
  extend Macros
  def self.with_callee(name) = include(Module.new { p __callee__; attr_reader name })
  def self.with_self_callee(name) = include(Module.new { p self.__callee__; attr_reader name })
  class << self
    PREFIX = :singleton
    def with_singleton(name) = include(Module.new { attr_reader name; define_method(:prefix) { PREFIX } })
  end
  def self.taken_away(name) = include(Module.new { attr_reader name })
  with_const :a
  with_cvar :b
  with_cvar_def :c
  with_nesting :d
  with_callee :e
  with_self_callee :g
  with_singleton :h
  class << self; undef taken_away; end
  taken_away :f
end
p User.new.value, User.new.b, User.new.kind
