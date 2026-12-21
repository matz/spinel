# A class-body macro whose hook calls JSON.load compiles in a program
# with a send of a computed name handed one plain argument (a handler's
# `send(@m, err)`, its value stored or returned). Spinel's run-time send
# by name reaches the program's methods and builtins that make no method
# and evaluate no code, and leaves Kernel's load private, so what it runs,
# or a Method it answers, may do what any program method may.
require "json"

module Macros
  def attribute(name)
    declare(name)
    define_method(name) { "#{name}!" }
  end
end

class Handler
  def initialize(m) = @m = m
  def run(err) = send(@m, err)
  def shout(e) = "!#{e}"
  def quiet(e) = e.downcase
end

class Todo
  extend Macros
  def self.declare(name) = (@names ||= []) << JSON.load(JSON.generate([name.to_s]))
  def self.names = @names
  attribute :title
  attribute :body
end

m = ARGV.size > 9 ? :quiet : :shout
kept = Handler.new(:quiet).send(m, "Y")
p Todo.new.title, Todo.new.body, Todo.names
p Handler.new(:shout).run("x"), Handler.new(:quiet).run("Z"), kept
