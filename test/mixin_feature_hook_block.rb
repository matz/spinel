# A module keeps a block in an ivar and its append_features runs it as the class's
# (ActiveSupport::Concern's `included do`): the block runs in each class that mixes
# the module in, and in no other.

module Concern
  def append_features(base)
    super
    base.class_eval(&@_included_block) if instance_variable_defined?(:@_included_block)
  end

  def included(base = nil, &block)
    if base.nil?
      @_included_block = block
    else
      super
    end
  end
end

module Level
  def level = :level
end

module Finders
  def find(id) = [name, id]
end

module Behavior
  extend Concern

  included do
    include Level
    extend Finders
    define_method :shared do
      [:shared, self.class]
    end
    define_method :echo_base do |base|
      [:param, base]
    end
    def plain = :plain
  end

  def own = :own
end

# a constant in the block is the one of the module the block is written in
module Helper
  def helper = :top
end

module Scoped
  extend Concern

  module Helper
    def helper = :nested
  end

  included do
    include Helper
  end
end

module Outer
  module Helper
    def helper = :outer
  end

  class D
    include Scoped
  end
end

# (no block: the condition is false, and the module is mixed in all the same)
module Bare
  extend Concern
  def bare = :bare
end

class Base
  def self.tests = [:a, :b, :c, :plain, :shared].select { |m| method_defined?(m) }
end

class A < Base
  include Behavior
  def a = :a
end

class B < Base
  include Behavior
  include Bare
  def b = :b
end

class C < Base
  include Bare
  def c = :c
end

p A.tests, B.tests, C.tests
p A.new.shared, B.new.shared, A.new.echo_base(:ok)
p A.new.plain, A.new.own, A.new.level, B.new.level, B.new.bare, C.new.bare
p A.find(1), B.find(2)
p [A, B, C].map { |k| k.include?(Level) }
p [A, B, C].map { |k| k.include?(Behavior) }
p C.respond_to?(:find), C.method_defined?(:shared)
p Outer::D.new.helper

# A module mixed in ahead of the body that gives a later module its block
module Marks
  def mark = [:mark, name]
end

module Marking
  def append_features(base)
    super
    base.extend(Marks)
    base.class_eval(&@setup_block) if instance_variable_defined?(:@setup_block)
  end

  def setup(&block)
    @setup_block = block
  end
end

module Early
  extend Marking
  def early = :early
end

class E
  include Early
end

module Late
  extend Marking
  setup do
    def late = :late
  end
end

class F
  include Late
end

p E.mark, E.new.early, F.mark, F.new.late
p((E.new.late rescue :none))
