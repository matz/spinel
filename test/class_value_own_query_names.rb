# A class method named as one of Module's queries (method_defined?, const_defined?, instance_method), reached
# through a variable: the class that defines it answers its own, a class beside it answers Module's.
class Ledger
  RATE = 1
  @@total = 2
  def post = 1
  def self.method_defined?(name, inherit = true) = [:own_method, name]
  def self.public_method_defined?(name) = [:own_public, name]
  def self.private_method_defined?(name) = [:own_private, name]
  def self.protected_method_defined?(name) = [:own_protected, name]
  def self.const_defined?(name, inherit = true) = [:own_const, name]
  def self.const_get(name, inherit = true) = [:own_get, name]
  def self.class_variable_defined?(name) = [:own_cvar, name]
  def self.instance_method(name) = [:own_instance, name]
end
class Receipt
  RATE = 3
  @@total = 4
  def post = 2
  private def tear = 3
end
module Stamp
  RATE = 5
  def post = 4
end
class Journal < Ledger; end

def ask(k)
  p k.method_defined?(:post), k.public_method_defined?(:post), k.private_method_defined?(:tear)
  p k.protected_method_defined?(:post), k.const_defined?(:RATE), k.const_get(:RATE)
  p k.class_variable_defined?(:@@total)
  m = k.instance_method(:post)
  p m.is_a?(Array) ? m : m.name
end
[Ledger, Receipt, Stamp, Journal].each { |k| ask(k) }

# a variable that only ever holds classes
def typed(k) = k.method_defined?(:tear)
p typed(Ledger), typed(Receipt)

# beside a value that is no class
[Ledger, Receipt, 5].each do |v|
  p v.method_defined?(:post)
rescue NoMethodError => e
  puts e.message
end

# with no argument: the class's own takes it, Module's counts it
class Tally
  def self.method_defined?(*names) = names
end
def bare(k) = k.method_defined?
[Tally, Receipt].each do |k|
  p bare(k)
rescue ArgumentError => e
  puts e.message
end
