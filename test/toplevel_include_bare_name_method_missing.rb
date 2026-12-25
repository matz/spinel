# A top-level include that runs after other code, in a program with a
# method_missing: a bare name in a block run by instance_exec is the
# module's method, not a name for the hook.
class Ex
  def initialize(&b) = @b = b
  def go = instance_exec(&@b)
  def method_missing(name, *args) = name == :lobby ? "L" : super
  def respond_to_missing?(name, all = false) = name == :lobby || super
  def own = greet_all
end

puts "start"

module Inner
  def greet_inner = "inner"
end

module Greeting
  include Inner
  def greet(name) = "hello #{name}"
  def greet_all = greet("all")
  def greet_lobby = greet(lobby)
end
include Greeting

puts Ex.new { greet("x") }.go
puts Ex.new { greet_all }.go
puts Ex.new { greet_lobby }.go
puts Ex.new { greet_inner }.go
puts Ex.new { lobby }.go
puts Ex.new { 1 }.own
begin
  Ex.new { nope }.go
rescue NameError => e
  puts e.message
end
