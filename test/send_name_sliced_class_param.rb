# A send by a name sliced out of a String, to a class, a module or a Proc that
# a parameter or an instance variable holds: the program's literals are its
# names.
module Json
  def self.dump(x) = "json #{x}"
end

module Yaml
  def self.dump(x) = "yaml #{x}"
end

class Text
  def self.dump(x) = "text #{x}"
  def dump(x) = "a text's #{x}"
end

class Plain
  def dump(x) = "plain #{x}"
end

NAMES = [:dump, :call, :new]

def run(mod, option) = mod.send(option[2..], 1)
puts run(Json, "--dump")
puts run(Yaml, "--dump")
puts run(Text, "--dump")

def run_public(mod, option) = mod.public_send(option[2, 9], 2)
puts run_public(Json, "--dump")

def run_match(mod, option)
  option =~ /--(\w+)/
  mod.__send__($1, 3)
end
puts run_match(Yaml, "--dump")

class Runner
  def initialize(mod, option)
    @mod = mod
    @name = option[/\w+/]
  end

  def run = @mod.send(@name, 4)
end
puts Runner.new(Json, "--dump").run

def apply(f, option) = f.send(option[2..], 5)
puts apply(proc { |x| x + 1 }, "--call")
puts apply(->(x) { x * 2 }, "--call")

def build(k, option) = k.send(option[2..], "no such thing")
puts build(ArgumentError, "--new").message

# a class at one call and an instance at another
def either(o, option) = o.send(option[2..], 6)
puts either(Text, "--dump")
puts either(Text.new, "--dump")
puts either(Plain.new, "--dump")
puts either(Json, "--dump")

begin
  run(Json, "--parse")
rescue NoMethodError => e
  puts e.message
end

# the name cut out of a Symbol
def cut(k, name) = (k.send(name[1..], 7) rescue $!.class)
puts cut(Json, :_dump), cut(Text, :_dump), cut(Json, :_parse)

# two methods handed one name, whose index has its type late
class Late
  def go_up(*a) = [:up, *a]
  def go_on(*a) = [:on, *a]
end
def from(i) = i > 2 ? from(i - 1) : (2..)
def first(a) = last(a)
def second(b) = [last(b), Late.new.send(b, 2)]
def last(x) = Late.new.send(x)
def both(s) = [first(s), second(s)]
def cut_late(n, i) = both(n[from(i)])
p cut_late(["x_go_on", 1][ARGV.size], 4)
p cut_late(["x_go_up", 1][ARGV.size], 3)
