# An empty method answers nil, as a body of `nil` does. In a module it was
# typed untyped, which --warn-widen named with no cause (the Makefile's
# infer-test compiles this with --warn-widen).
module Hooks
  def hook
  end

  def run
    hook
    1
  end

  def answer
    hook.nil?
  end
end

class A
  include Hooks
end

class B
  include Hooks

  def hook
    :b
  end
end

p A.new.run
p A.new.answer
p B.new.run
p B.new.answer
