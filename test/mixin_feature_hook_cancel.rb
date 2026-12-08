# The program's one mixin is cancelled by the module's append_features: no class mixes a
# module in, and a class asked about the module still answers.

module Quiet
  def self.append_features(base) = false
  def hi = :hi
end

class A
  include Quiet
end

p A.include?(Quiet), A < Quiet
p((A.new.hi rescue :none))
