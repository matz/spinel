# A module mixed into Proc, and what a `class Proc` reopening declares,
# reaches a Proc typed and boxed. Before, only the reopening's own defs did:
# an include or prepend was refused, a boxed call raised NoMethodError, and a
# prepended `arity` silently answered Proc's own.
module Tagged
  def tag = 1
  def bump
    @count ||= 0
    @count += 1
  end
end

module Louder
  def arity = super + 100
  def call(*) = 9
end

module Quiet
  def lambda? = :no
end

class Proc
  include Tagged
  include Quiet
  alias_method :builtin_hash, :hash
  attr_accessor :label
end
Proc.prepend(Louder)

f = proc { |a| a }
p f.tag
p f.arity
p f.call(3)
# an include stays behind Proc's own method
p f.lambda?
f.bump
p f.bump
p proc {}.bump
f.label = "x"
p f.label
p f.instance_variable_get(:@label)
p f.builtin_hash == f.builtin_hash

boxed = [f, 1][0]
p boxed.tag
p boxed.label
p [proc {}, lambda {}].map(&:tag)
p proc { |a, b| }.curry.tag
