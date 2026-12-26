# spinel: not-cruby: CRuby makes the alias, where Spinel's method raises NotImplementedError
# An alias_method with a literal new name and an old name
# only the run gives (in a class body, an included hook, a class_eval block):
# the new method is there from the statement on, and
# calling it raises NotImplementedError (it is not left undefined).
def check
  puts yield.inspect
rescue NotImplementedError => e
  puts e.message.split(": ", 2).first
rescue NoMethodError => e
  puts "NoMethodError"
end

class Stack < Array
  p method_defined?(:head)
  alias_method :head, [:first, 2.5][0]
  p method_defined?(:head)
end

class Foo
  def first = 1
  n = :first
  alias_method :top, n
  alias_method :pick, ARGV.size > 99 ? :last : :first
end

module Counted
  def self.included(base)
    base.class_eval do
      alias_method :count_all, :size
    end
    base.alias_method :head, [:first, 2.5][0]
  end
end

class Pile < Array
  include Counted
end

class Deck < Array; end
Deck.class_eval do
  alias_method :top, "fir" + "st"
end

check { Stack.new.head }
check { Foo.new.top }
check { Foo.new.pick }
check { Foo.new.first }
p Foo.instance_methods(false).sort
check { Pile.new([4]).count_all }
check { Pile.new([4]).head }
check { Deck.new([5]).top }
p Pile.new.respond_to?(:head), Deck.method_defined?(:top)
