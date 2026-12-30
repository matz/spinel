# Class.new(Lib::Node) where Lib is also written into another namespace: the superclass's comes first, another module's is no matter.
module Replacement
  module Node; end
end
module Lib
  class Node; def x = "lib"; end
end
module Other; end
class Base; end
Base::Lib = Replacement
class Child < Base
  begin
    Built = Class.new(Lib::Node)
  rescue TypeError => e
    puts e.class
  end
end
module Third; end
Third::Kit = Replacement
module Kit
  class Node; def x = "kit"; end
end
class Child
  p Class.new(Kit::Node).new.x
end
# (...nor what a class above some other class holds, by a write or a class of its own)
class Other2; end
Other2::Bin = Replacement
class Unrelated < Other2
  class Kit; end
end
module Bin
  class Node; def x = "bin"; end
end
class Child
  p Class.new(Bin::Node).new.x
end
class Mixes
  module Held; module Box; module Node; end; end; end
  include Held
end
module Box
  class Node; def x = "box"; end
end
class Mixed < Mixes
  p((Class.new(Box::Node) rescue $!.class))
end
class Child
  p Class.new(Box::Node).new.x
end
