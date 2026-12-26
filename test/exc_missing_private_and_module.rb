# A private method_missing of the exception classes takes a missing name; a
# module's and another class's own leave the exceptions to theirs.
module Unrelated
  def method_missing(n, *a) = super
end
class Foo; include Unrelated; end
class Other; def zork = :other; end

class StandardError
  private def method_missing(n, *a) = [:mm, n, a]
  def hi = puts("hi")
end
class E < StandardError
  private
  def method_missing(n, *a) = [:e, n]
end

p Other.new.zork
begin
  raise "x"
rescue => e
  p e.zork, e.zork(1, 2)
  e.hi
end
begin
  raise E
rescue E => e
  p e.zork
end
