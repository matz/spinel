# spinel: reject-subclass: include of the builtin module Enumerable in code of a class or module body that may not run
# An include of a builtin module in an iterator's block of a class body (a
# block that may never run): refused.
class Bag
  [].each { include Enumerable }
  def each = yield(1)
end
p((Bag.new.map { _1 } rescue $!.class))
