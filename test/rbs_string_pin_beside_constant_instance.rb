# A constant holding an instance a program class's constructor made
# (APP = Box.new) is no class below String: reading it as an argument does
# not make a String subclass's instance reach every method of the name that
# reads the argument back (Label#to_s here, then every `to_s`), so a
# `#: (String) -> String` pin keeps its String, and a Hash[String, String]
# built from it fits a slot of that type.

class Request
  attr_accessor :path_params #: Hash[String, String]?

  #: (String) -> String
  def self.seg_value(path)
    path.to_s
  end
end

class Label
  def initialize(text) = @text = text
  def to_s = @text
end

class Router
  #: (String, Request) -> void
  def match(path, request)
    h = { "" => "" }
    h.delete("")
    h["id"] = Request.seg_value(path)
    request.path_params = h
  end
end

class Box
end

APP = Box.new

r = Request.new
Router.new.match("/12", r)
p r.path_params

def make_label = Label.new(APP)
p make_label.to_s.class

# A String subclass's instance still goes through a String pin as itself.
class Name < String
  def shout = upcase + "!"
end

#: (String) -> String
def echo(s) = s

n = Name.new("ada")
p echo(n), echo(n).class, n.shout

# Constants made by values the pass reads (a conversion, an operator, a
# frozen literal, a method whose answer is a Hash) are no classes either.
class Table
  def self.empty
    t = { "" => "" }
    t.delete("")
    t
  end
end
NONE = Table.empty
LIMIT = (ENV["NO_SUCH_LIMIT"] || "8").to_i
CHUNK = 16 * 1024
BLANK = "".freeze
def make_more = Label.new([NONE, LIMIT, CHUNK, BLANK])
r2 = Request.new
Router.new.match("/34", r2)
p r2.path_params, LIMIT, CHUNK, BLANK.frozen?, make_more.to_s.size

# A constant a reflective call made may be the subclass: its instances
# still go through a String pin as themselves.
K = Object.const_get(:Name)
k = K.new("cy")
p echo(k), echo(k).class, k.shout

# A class-side method answering self answers the class: a constant it gave
# makes the subclass's instances.
class Name
  def self.me = self
end
K2 = Name.me
k2 = K2.new("dd")
p echo(k2), echo(k2).class, k2.shout

# Two methods answering each other, one of them a class: either asked first
# answers it.
def ans_a(flag) = flag ? ans_b(false) : Name
def ans_b(flag) = ans_a(flag)
FIRST = ans_a(false)
K3 = ans_b(false)
k3 = K3.new("ee")
p echo(k3), echo(k3).class, FIRST

# Locals written from each other end the read (no class through them).
def loop_locals
  x = nil
  y = nil
  x = y
  y = x
  x
end
K4 = loop_locals
p K4
