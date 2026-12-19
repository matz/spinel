# "G" and "em" spell Gem, but pieces that short name nothing: builtins/gem stays out, so its
# Gem::Specification.include? does not take a class value's Module#include?
module Runnable; end
class Base; include Runnable; end
class Plain < Base; end
def add(kind = nil)
  kind ||= Class.new(Base)
  kind.include?(Runnable)
end
pieces = ["G", "em"]
by = "_by"
p add(Plain), add
p [3, 1, 2].send(("sort" + by).to_sym) { |x| -x }
p pieces.join
