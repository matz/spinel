# `raise E, Forest` hands Forest to E.exception, the program's initialize
class Holder < StandardError
  def initialize(k) = (@got = k.new("x"); super("held"))
  def got = @got
end
class Base
  def initialize(n) = @n = n
  def n = @n
end
class Forest < Base; end
p Forest.new(3).n
begin
  raise Holder, Forest
rescue Holder => e
  p e.got.n
end
