# A constant of a builtin class's singleton class is found from the singleton
# class of every class below it, and from no other.
class Object
  class << self
    ROOT = 7
    const_set(:SET, 8)
  end
end
class BasicObject
  class << self
    BASE = 9
  end
end
class StandardError
  class << self
    KIND = "error"
  end
end

class Plain
  class << self
    def root = ROOT
    def set = SET
    def base = BASE
    def kind = KIND
  end
  def self.outside = ROOT
end
class Written < Object
  class << self
    def root = ROOT
  end
end
class Deeper < Written
  class << self
    def root2 = ROOT
  end
end
class Boom < ArgumentError
  class << self
    def root = ROOT
    def kind = KIND
  end
end
Pair = Struct.new(:a) do
  class << self
    def root = ROOT
  end
end
module Mod
  class << self
    def root = ROOT
  end
end
# Object is no ancestor of a class below BasicObject, nor its singleton class
class Bare < BasicObject
  class << self
    def root = ROOT
    def base = BASE
    def root? = defined?(ROOT)
  end
end
class Barer < Bare
  class << self
    def root = ROOT
  end
end

p Plain.root, Plain.set, Plain.base
p Written.root, Deeper.root2
p Boom.root, Boom.kind
p Pair.root
p Bare.base, Bare.root?
[-> { Plain.kind }, -> { Plain.outside }, -> { Mod.root }, -> { Bare.root }, -> { Barer.root }].each do |f|
  f.call
rescue NameError => e
  puts e.message
end

# a module Object extends is one of those ancestors
module Shared
  WIDTH = 5
end
class Object
  extend Shared
end
class Wide
  class << self
    def width = WIDTH
  end
end
p Wide.width
