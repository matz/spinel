# A parameter that only receives nil hands the nil on: a String or an
# Array parameter it is passed to answers respond_to? as nil does
def ask(s)
  puts s.respond_to?(:to_str)
  puts s.respond_to?(:upcase) ? "string" : "no string"
  if s.respond_to?(:to_str)
    puts "text"
  elsif s.nil?
    puts "nil"
  end
  s = "null" if s.nil?
  puts s
end
def one(x) = ask(x)
one(nil)

def ask_key(s)
  puts s.respond_to?(:to_str)
  s = "null" if s.nil?
  puts s
end
def by_key(x:) = ask_key(x)
by_key(x: nil)

def ask_two(s)
  puts s.respond_to?(:to_str)
  s = "null" if s.nil?
  puts s
end
def inner(x) = ask_two(x)
def outer(x) = inner(x)
outer(nil)

def ask_sent(s)
  puts s.respond_to?(:to_str)
  s = "null" if s.nil?
  puts s
end
def sent(x) = ask_sent(x)
send(:sent, nil)

def ask_default(s)
  puts s.respond_to?(:to_str)
  s = "null" if s.nil?
  puts s
end
def default(x = nil) = ask_default(x)
default

def ask_local(s)
  puts s.respond_to?(:to_str)
  s = "null" if s.nil?
  puts s
end
def local(x)
  y = x
  ask_local(y)
end
local(nil)

def ask_ary(a)
  puts a.respond_to?(:push)
  a = [1] if a.nil?
  p a
end
def ary(x) = ask_ary(x)
ary(nil)

class Reader
  def initialize(src)
    src = src.read if src.respond_to?(:read)
    @text = src.respond_to?(:to_str) ? src : "empty"
    src = "a" if src.nil?
    @src = src
  end
  attr_reader :text, :src
end
class Loud < Reader
  def initialize(src)
    super(src)
  end
end
l = Loud.new(nil)
puts l.text, l.src

# a block's optional parameter that the yield leaves out takes its nil default
def ask_block(s)
  puts s.respond_to?(:to_str)
  s = "null" if s.nil?
  puts s
end
def none = yield
def first = yield(1)
none { |x = nil| ask_block(x) }
first { |_a, x = nil| ask_block(x) }
ask_block("q")
