# `send` with a runtime name, on self, in a method of `class << self` whose
# module has a singleton attribute: self is the module or class there, as in a
# `def self.` method.
module M
  def self.four(a, b, c, d) = a + b + c + d
  def self.two(a, b) = a * b
  def self.eight(a, b, c, d, e, f, g, h) = [a, b, c, d, e, f, g, h].join
  def self.kw(a, k: 0) = a + k
  def self.blk(a) = yield(a)

  class << self
    attr_accessor :handler

    def handle(o) = send(o[:h] || handler, 1, 2, 3, 4)
    def pair = send(handler, 3, 4)
    def all_eight = send(handler, 1, 2, 3, 4, 5, 6, 7, 8)
    def splat(a) = send(handler, *a)
    def keyword = send(handler, 1, k: 5)
    def block = send(handler, 6) { |x| x * 7 }
    def short = send(handler, 1)
  end
end

M.handler = :four
p M.handle({})
p M.splat([4, 3, 2, 1])
M.handler = :two
p M.pair
p M.handle({ h: :four })
M.handler = :eight
p M.all_eight
M.handler = :kw
p M.keyword
M.handler = :blk
p M.block
M.handler = :four
begin
  M.short
rescue ArgumentError => e
  p e.message
end
M.handler = :nothing
begin
  M.pair
rescue NoMethodError => e
  p e.message
end

class Base
  def self.name_it = "base"
  class << self
    attr_accessor :reader
    def call_reader = send(reader, 1, 2, 3)
    def join(a, b, c) = [name_it, a, b, c].join(",")
  end
end
class Sub < Base
  def self.name_it = "sub"
end
Base.reader = :join
Sub.reader = :join
p Base.call_reader, Sub.call_reader
