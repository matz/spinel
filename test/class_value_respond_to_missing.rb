# respond_to? on a class held in a parameter asks the class's own
# respond_to_missing?, as it does on the class written as a constant.
class Plain
  def self.real = 1
  def self.hidden = 2
  private_class_method :hidden
end

class Hook
  def self.respond_to_missing?(name, all)
    puts "ask #{name.inspect} #{all.inspect}"
    name == :dyn || (all && name == :closed)
  end
  def self.real = 1
  def self.hidden = 2
  private_class_method :hidden
end

class Below < Hook; end

def ask_dyn(k) = k.respond_to?(:dyn)
def ask_str(k) = k.respond_to?("dyn")
def ask_closed(k, all) = k.respond_to?(:closed, all)
def ask_real(k) = k.respond_to?(:real)
def ask_hidden(k) = k.respond_to?(:hidden)
def ask_hidden_all(k) = k.respond_to?(:hidden, true)
def ask_named(k, name) = k.respond_to?(name)

p ask_dyn(Plain), ask_str(Plain), ask_closed(Plain, true), ask_real(Plain), ask_hidden(Plain), ask_hidden_all(Plain), ask_named(Plain, :dyn)
p ask_dyn(Hook), ask_str(Hook), ask_real(Hook), ask_hidden(Hook), ask_hidden_all(Hook), ask_named(Hook, :dyn), ask_named(Hook, :other)
p ask_closed(Hook, true), ask_closed(Hook, false), ask_closed(Hook, nil), ask_closed(Hook, 1)
p ask_dyn(Below), ask_real(Below), ask_closed(Below, true)

# one an extended module gives, one of a `class << self`, and one with super
module Finder
  def respond_to_missing?(name, all = false) = name.to_s.start_with?("find_") || super
end
class Table
  extend Finder
end
class Rows < Table
  class << self
    private

    def respond_to_missing?(name, all) = name == :each_row || super
  end
end
def ask_find(k) = [k.respond_to?(:find_x), k.respond_to?(:each_row), k.respond_to?(:other)]
p ask_find(Table), ask_find(Rows), ask_find(Plain), ask_find(String)

# one that raises, asked only for a method the class does not have
class Raising
  def self.respond_to_missing?(name, all) = raise(ArgumentError, "no #{name}")
  def self.real = 1
end
def rescued(k)
  k.respond_to?(:absent)
rescue ArgumentError => e
  e.message
end
p rescued(Raising), rescued(Plain), ask_real(Raising)

# an answer that is no Boolean
class Five
  def self.respond_to_missing?(name, all) = name == :five ? 5 : nil
end
class Zero
  def self.respond_to_missing?(name, all) = 0
end
def ask_five(k) = k.respond_to?(:five)
def ask_six(k) = k.respond_to?(:six)
p ask_five(Five), ask_six(Five), ask_five(Zero), ask_five(Plain)

# classes and instances in one list, and a class with no hook among them
class Item
  def respond_to_missing?(name, all) = name == :item
end
[Five, Plain, Item, Item.new, Plain.new, 1, nil].each { |v| p [v.respond_to?(:five), v.respond_to?(:item)] }

# beside a class that defines respond_to? itself
class Own
  def self.respond_to?(name, all = false) = name == :own
end
def ask_own(k) = k.respond_to?(:own)
p ask_own(Own), ask_dyn(Own), ask_own(Plain), ask_five(Own), ask_five(Five)

# before the hook is defined there is none to ask
class Later; end
def ask_later(k) = k.respond_to?(:later)
p ask_later(Later), ask_later(Plain)
