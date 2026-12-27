# initialize methods of the program's own classes, a module mixed into one, and
# a Struct.new block take no Module.new
class Base
  def self.helpers(&b) = class_eval(&b)
  def self.new(*a) = super
end
class App < Base; end
module Named
  def initialize(n) = @n = n
  attr_reader :n
end
class Item
  include Named
end
module Digest2
  class Class
    def initialize = @k = "own"
    attr_reader :k
  end
end
Pt = Struct.new(:x) do
  def initialize(x) = super(x * 2)
end
M = Module.new do
  def hi = "hi"
end
class App; include M; end
p App.new.hi, Item.new(3).n, Digest2::Class.new.k, Pt.new(4).x

# a builtin given to a local is no constant of another name
klass, marker = Class, 1
p klass, marker
