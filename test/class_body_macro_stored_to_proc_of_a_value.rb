# A class-body macro whose define_method takes its name from a parameter
# compiles where its hook calls a Proc the program made with `to_proc` of
# a value the load record cannot read (an option's value: a Proc, a
# Method, an object with its own to_proc, or a Symbol). The record asks
# what the program's methods may do, which is what such a Proc may run,
# not anything.
class Gen
  def initialize(opts)
    aj = opts[:as_json]
    @as_json = aj ? aj.to_proc : nil
  end
  def run(x) = @as_json ? @as_json.call(x) : x
end

class Fmt
  def initialize(m) = @pr = m.to_proc
  def run(x) = @pr.call(x)
end

class Shout
  def to_proc = ->(s) { s.upcase + "!" }
end

class Wrap
  def wrap(s) = "<#{s}>"
end

module Macros
  def attribute(name)
    declare(name)
    define_method(name) { @h[name] }
  end
end

class Todo
  extend Macros
  def initialize = @h = {title: "t", body: "b"}
  def self.declare(n) = (@names ||= []) << Gen.new({as_json: proc { |s| s.to_s }}).run(n)
  def self.names = @names
  attribute :title
  attribute :body
end

todo = Todo.new
puts todo.title, todo.body
p Todo.names
p Gen.new({}).run("x")
p Gen.new({as_json: proc { |s| s * 2 }}).run("x")
p Gen.new({as_json: Wrap.new.method(:wrap)}).run("x")
p Gen.new({as_json: Shout.new}).run("x")
p Fmt.new(:upcase).run("x"), Fmt.new(:reverse).run("xy")
