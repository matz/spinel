# Keywords reach a delegator's target as keywords through another name of the
# delegator too: an alias, alias_method, and a delegator to a delegator. And a
# delegator to a builtin's method stays as it was where the program calls a
# method of its own of that name with keywords.
require 'forwardable'
require 'stringio'
class Core
  def read(_p = '', prompt: _p) = prompt
  def go(k: 0) = k
end
class A
  extend Forwardable
  def_delegator :@core, :read
  def_delegators :@core, :go
  alias ask read
  alias_method :went, :go
  def initialize = @core = Core.new
end
class B
  extend Forwardable
  def_delegator :@a, :read, :outer
  def initialize = @a = A.new
end
p A.new.ask(prompt: 1), A.new.went(k: 2), B.new.outer(prompt: 3), B.new.outer(4)

class Other
  def write(*a, **k) = [a, k]
  def pack(*a, **k) = [a, k]
  def floor(*a, **k) = [a, k]
  def strftime(*a, **k) = [a, k]
  def first(*a, **k) = [a, k]
  def push(*a, **k) = [a, k]
  def call(*a, **k) = [a, k]
end
o = Other.new
p o.write(1, l: 1), o.pack(l: 1), o.floor(l: 1), o.strftime(l: 1), o.first(l: 1), o.push(l: 1), o.call(l: 1)
class Held
  extend Forwardable
  def_delegators :@io, :write, :string
  def_delegators :@list, :pack, :push
  def_delegators :@float, :floor
  def_delegators :@time, :strftime
  def_delegators :@enum, :first
  def_delegators :@code, :call
  def initialize
    @io = StringIO.new
    @list = [65]
    @float = 2.57
    @time = Time.at(0).utc
    @enum = [1, 2].each
    @code = ->(a, k: 0) { [a, k] }
  end
end
h = Held.new
h.write('x', 'y')
h.write('z', level: 1)
p h.string, h.pack('C'), h.floor(1), h.strftime('%Y'), h.first(1)
p h.push(2, by: 3), h.call(1, k: 5), h.call(1)
