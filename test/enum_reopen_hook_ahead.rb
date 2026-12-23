# A hook runs at a class header, ahead of the reopening of Enumerable below it: the call in it keeps the builtin.
class Zb
  def self.inherited(k)
    super
    p({ 2 => 1 }.count)
  end
end
class Zk < Zb; end
module Enumerable
  def count(*) = :prog
end
