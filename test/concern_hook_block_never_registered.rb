# No included block with a def that may run is registered (a dead branch, a proc
# never called, a nested def, a lambda nothing calls, a class body, a def after
# `next`), and a builtin that runs its block at once keeps none: the program runs.
class Module
  def attr_reader_text(*syms)
    syms.each do |sym|
      class_eval(<<-EOS, __FILE__, __LINE__ + 1)
        def self.#{sym}
          @@#{sym}
        end
      EOS
    end
  end
  alias :cattr_reader_text :attr_reader_text

  def attr_pair_text(*syms)
    attr_reader_text(*syms)
  end
end
p Module.method_defined?(:attr_reader_text), Class.new.respond_to?(:attr_pair_text)
module Concern
  def append_features(base)
    base.class_eval(&@_included_block) if instance_variable_defined?(:@_included_block)
    super
  end

  def included(base = nil, &block)
    @_included_block = block if base.nil?
  end
end

module Greeter
  extend Concern
  if false
    included do
      def hi = :hi
    end
  end
  later = proc do
    included do
      def hi = :later
    end
  end
  if ARGV.empty?
    class_eval do
      def direct = :direct
    end
  end
  false && included { def hi = :and }
  nil && included { def hi = :nil }
  true || included { def hi = :or }
  false and included { def hi = :andw }
  /a/ || included { def hi = :re }
  until true
    included { def hi = :until }
  end
  unless 1
    included { def hi = :int }
  end
  included { def hi = :sym } unless :a
  included { def hi = :str } unless "s"
  included { def hi = :ary } unless [1]
  included { def hi = :lam } unless -> {}
  tap do
    def a1 = 1
  end
  self.then do
    def a2 = 1
  end
  loop do
    def a3 = 1
    break
  end
  catch(:done) do
    def a4 = 1
  end
  !true && included { def hi = :not }
  !nil || included { def hi = :notn }
  def self.reg(&block)
    def unused(block) = (@_included_block = block)
  end
  reg do
    def hi = :nested
  end
  included do
    f = -> { def hi = :lam }
  end
  included do
    g = proc { def hi = :proc }
    -> { def hi = :stmt }
    nil
  end
  included do
    class Helper
      def hi = :class
    end
  end
  included do
    next if true
    def hi = :next
  end
  def hello = :hello
end

class Person
  include Greeter
end

p Person.new.hello
