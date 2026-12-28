# a plain `method(:public_send)` capture on a parameter calls the program's own
# public_send, as it does on the constant
class Store
  def self.public_send(n) = "own #{n}"
  def self.foo = 1
  def self.secret = 2
  private_class_method :secret
  def public_send(n) = "instance #{n}"
end

module Shouts
  def public_send(n) = "shouts #{n}"
end

class Loud
  extend Shouts
  def self.foo = 3
end

class Base
  class << self
    def public_send(n) = "base #{n}"
    def foo = 4
  end
end

class Leaf < Base
end

def ask(k) = k.method(:public_send).call(:foo)
def hidden(k) = k.method(:public_send).call(:secret)

[Store, Loud, Leaf, Store.new].each { |x| p ask(x) }
[Store].each { |x| p hidden(x) }
