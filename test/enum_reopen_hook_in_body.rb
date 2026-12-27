# A hook the reopening itself defines runs while the body does, ahead of the count below it.
module Enumerable
  def self.method_added(n)
    p({ a: 1 }.count) if n == :other
  end
  def other = 1
  def count(*) = :prog
end
