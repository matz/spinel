# Body calls the class method_missing does not take: a hook defined or extended
# only later, one with super in it, and Module's own private names
class Early
  begin
    foo
  rescue NameError
    puts "no hook yet"
  end
  def self.method_missing(n, *a) = puts("mm #{n}")
  foo
  self.public
  self.protected
  self.private
  self.public
  p self.block_given?
  self.puts "own puts"
end

module Dsl
  def method_missing(n, *a) = puts("Dsl #{n}")
end
module Helpers
  begin
    reg
  rescue NameError
    puts "not extended yet"
  end
  extend Dsl
end

class Base
  def self.method_missing(n, *a) = super
end
class Passed < Base
  begin
    foo
  rescue NameError => e
    p e.name
    puts e.message
  end
end

module Mod
  def self.method_missing(n, *a) = puts("Mod #{n}")
  self.module_function
  self.private
end

p Mod.anything
