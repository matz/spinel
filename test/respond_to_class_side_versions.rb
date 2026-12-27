# A respond_to? of a class method answers as of where it runs: a class
# method a method defines later, asked by a name the run decides, by a
# value that holds the class, or by a constant that holds a class value.

class Cfg
end
def cfg_setup = (def Cfg.k = :mk)
n = [:k, :j][ARGV.size]
p Cfg.respond_to?(n)
cfg_setup
p Cfg.respond_to?(n)

class Base
end
class Kid < Base
end
def base_setup = (def Base.k = :mk)
x = [Kid, Base][ARGV.size]
p x.respond_to?(n)
base_setup
p x.respond_to?(n)
p Kid.respond_to?(n)

pn = [:pk, :j][ARGV.size]
class Priv
  def self.pk = 1
  private_class_method :pk
end
p Priv.respond_to?(pn)
p Priv.respond_to?(pn, true)
class Priv
  public_class_method :pk
end
p Priv.respond_to?(pn)

module Mod
end
def mod_setup = (def Mod.z = 2)
z = [:z, :j][ARGV.size]
v = [Mod, 1][ARGV.size]
p v.respond_to?(z)
mod_setup
p v.respond_to?(z)

class Undo
  class << self
    def w = 1
  end
end
w = [:w, :j][ARGV.size]
p Undo.respond_to?(w)
class Undo
  class << self
    undef_method :w
  end
end
p Undo.respond_to?(w)

class Later
  def self.setup
    class << self
      def k = :mk
    end
  end
end
Held = { a: Later, b: [] }[:a]
p Held.respond_to?(:k)
Later.setup
p Held.respond_to?(:k)
p Later.respond_to?([:new, :j][ARGV.size])
p Later.respond_to?([:name, :j][ARGV.size])

module Ext
  def e = 1
end
class Extended
end
e = [:e, :j][ARGV.size]
p Extended.respond_to?(e)
Extended.extend(Ext)
p Extended.respond_to?(e)

# A later reopening's visibility word, and a top-level def, seen by readers in a method
class Go
  def go = 1
end
def go_ask(o, n) = [o.respond_to?(n), o.respond_to?(:go)]
g = [:go, :j][ARGV.size]
p go_ask(Go.new, g)
class Go
  private :go
end
p go_ask(Go.new, g)

class Plain
end
def top_ask(o, n) = [o.respond_to?(n, true), o.respond_to?(:top_later, true), o.respond_to?(n)]
t = [:top_later, :j][ARGV.size]
p top_ask(Plain.new, t)
def top_later = 1
p top_ask(Plain.new, t)
