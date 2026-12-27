# A module's `alias` in a class that extends it and defines the original
# itself calls the module's method, not the class's.
module Commands
  def create_command(name = "x") = "module #{name} #{self}"
  alias_method :create_task, :create_command
  alias make_task create_task
  def each_task(*names, sep: ",") = yield(names.join(sep))
  alias tasks each_task
end

class Base
  extend Commands
  def self.create_command(name = "x") = "own " + super
  def self.each_task(*names, sep: ",", &block) = super(*names, "z", sep: sep, &block)
end

class Other
  extend Commands
  def self.create_command(name = "x") = "other"
end

class Plain
  extend Commands
end

class Sub < Base
  def self.create_command(name = "x") = "sub " + super
end

puts Base.create_command, Base.create_task, Base.make_task("y")
puts Other.create_command, Other.create_task
puts Plain.create_task, Sub.create_task, Sub.create_command
puts Base.tasks("a", "b", sep: "-") { |s| s.upcase }
puts Base.each_task("a") { |s| s }
p Base.respond_to?(:create_task), Base.method(:create_task).call("m")

module Named
  def hook = "hook #{inner}"
  alias run hook
  def inner = "module inner"
end

class Parent
  def self.hook = "parent"
end

module Chained
  def hook = "chained " + super
  alias go hook
end

class Child < Parent
  extend Chained
  def self.hook = "child " + super
end

class Caller
  extend Named
  def self.hook = "own " + super
  def self.inner = "own inner"
end

puts Child.go, Child.hook, Caller.run, Caller.hook

# the alias_method form, of a method that yields, asked with respond_to?
module Tasks
  def each_job(*names) = yield(names.join(","))
  alias_method :jobs, :each_job
end

class Board
  extend Tasks
  def self.each_job(*) = "own"
end

puts Board.jobs(1, 2) { |s| "got #{s}" }
p Board.respond_to?(:jobs), Board.each_job
