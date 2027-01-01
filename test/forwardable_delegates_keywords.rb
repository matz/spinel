# A method that Forwardable makes hands the keywords of its call on as
# keywords, beside positional arguments and a block, and a Hash in braces as
# the positional argument it is.
require 'forwardable'
class Core
  def read(_prompt = '', _add = false, prompt: _prompt, add: _add, right: nil) = [prompt, add, right]
  def one(k: 1) = k
  def need(a, k:) = [a, k]
  def any(*a, **k) = [a, k]
  def hash(h) = h
  def last(a, h = nil) = [a, h]
  def with_block(a, k: 0) = yield(a + k)
end
module Line
  extend Forwardable
  extend SingleForwardable
  def self.core = @core ||= Core.new
  def_single_delegators :core, :read, :one
  def_single_delegator :core, :read, :ask
end
class Held
  extend Forwardable
  def_delegators :@core, :need, :any, :hash, :last, :with_block
  def_delegator :@core, :any, :every
  def_delegators :@list, :push, :size
  def initialize = (@core, @list = Core.new, [])
  def list = @list
end
p Line.read('a', true), Line.read(prompt: 'b', right: 'c'), Line.read('d', right: 'e'), Line.read
p Line.one(k: 2), Line.one, Line.ask('f', add: 1), Line.ask
h = Held.new
p h.need(1, k: 2), h.any(1, 2), h.any(k: 3), h.any(1, k: 4), h.any, h.any({ k: 5 })
p h.every(6, z: 7), h.every
p h.hash({ a: 1 }), h.hash(a: 2), h.last(1, b: 3), h.last(1), h.last(1, { b: 4 })
p h.with_block(1, k: 2) { |x| x * 10 }, h.with_block(5) { |x| x + 1 }
opts = { k: 8 }
p h.need(9, **opts), h.any(**{}), h.any(*[1, 2], **opts)
h.push(1)
h.push(2, a: 3)
p h.list, h.size
begin
  h.need(1)
rescue ArgumentError => e
  puts e.message
end
begin
  h.need(1, k: 1, j: 2)
rescue ArgumentError => e
  puts e.message
end
begin
  Line.one(3)
rescue ArgumentError => e
  puts e.message
end
