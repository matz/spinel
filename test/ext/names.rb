# --ext-class fixture: the methods the program itself wrote (sp_ext_names),
# which a host asks before it defines one of the name again.
module ExtNames
  module Greet
    def hi = "hi"
    def self.up = 1
  end

  class Base
    def title = "base"
    def self.make = new
  end

  class Item < Base
    include Greet
    attr_accessor :n
    def initialize(n = 1) = @n = n
    def own(a = 1, *b, k: 2, &c) = "own"
    define_method(:made) { 1 }
    alias other own
    protected def prot = "prot"
    class << self
      def kind = 1
      private def hidden = 2
    end
    private def secret = "secret"
  end

  class Undone
    def a = 1
    def b = 2
    undef b
    def c = 3
    remove_method :c
  end

  Pair = Struct.new(:x) { def sum = x + 1 }

  class None; end

  def self.make = [Item.new, Undone.new, Pair.new(1), None.new]
end

class String
  def shout = upcase + "!"
end
def top(n) = n + 1
p ExtNames.make.size, "a".shout, top(1)
