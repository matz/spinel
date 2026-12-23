# Object#method and #public_method with a run-time name, where the receiver
# is an instance of one class at the first call the compiler reads and of
# another class at a later one.
class Command
  def initialize(name)
    @name = name
  end

  def arity(receiver)
    receiver.method(@name).arity
  end

  def public_arity(receiver)
    receiver.public_method(@name).arity
  end

  def call(receiver, *args)
    receiver.method(@name).call(*args)
  end
end

class Cli
  def list(limit)
    "list #{limit}"
  end
end

class Group
  def heading
    "heading"
  end
end

# (a String at the first call)
class Reader
  def arity(receiver, name)
    receiver.method(name).arity
  end
end

def pick(kind)
  { "cli" => Cli, "group" => Group }[kind].new
end

def each_receiver(kind)
  [pick(kind)].map { |o| [o] }.first.each { |o| yield o }
end

p Command.new("list").arity(Cli.new)
p Command.new("list").public_arity(Cli.new)
puts Command.new("list").call(Cli.new, 3)
p Reader.new.arity("text", ["center"].first)
each_receiver("group") do |o|
  p Reader.new.arity(o, ["heading"].first)
  p Command.new("heading").arity(o)
  p Command.new("heading").public_arity(o)
  puts Command.new("heading").call(o)
  begin
    Command.new("list").arity(o)
  rescue NameError => e
    puts e.message
  end
end
