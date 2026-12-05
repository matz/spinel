# `&.` on a Thread attribute read through `scope.current`, in a program
# where a class method of the same name exists (activesupport's
# IsolatedExecutionState.key?: `@scope.current.state&.key?(key)`): a nil
# attribute returns nil without the call; a Hash, or a Class whose class
# method has the name, takes the call.
Thread.attr_accessor :state

module State
  @scope = Thread

  class << self
    attr_reader :scope

    def key?(key) = @scope.current.state&.key?(key)
    def delete(key) = @scope.current.state&.delete(key)
    def context = scope.current
  end
end

class Keys
  def self.key?(key) = key == :k
end

p State.key?(:a), State.delete(:a)
Thread.current.state = { a: 1 }
p State.key?(:a), State.key?(:b), State.delete(:a), Thread.current.state
Thread.current.state = Keys
p State.key?(:k), State.key?(:a)
Thread.current.state = nil
p State.key?(:a)

module Late
  def self.scope=(scope)
    @scope = scope
  end

  def self.key?(key) = @scope.current.state&.key?(key)

  self.scope = Thread
end
p Late.key?(:a)
