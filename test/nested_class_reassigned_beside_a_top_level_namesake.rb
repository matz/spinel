# A module that declares a class and assigns the same name where a library
# fails to load reads its own class, also where the top level has a class of
# that name.
require "json"

module Zed
  def self.decode(v) = 9
end

module A
  begin
    class Zed
      def self.decode(v) = v
    end

    class JSON
      def self.decode(v) = v
    end
  rescue LoadError
    Zed = Object
    JSON = Object
  end

  p Zed.decode(1)

  def self.read = [Zed.decode(2), Zed, JSON.decode(3), ::JSON.dump([4])]

  module B
    def self.read = Zed.decode(5)
  end

  module C
    Zed = 6
    def self.read = Zed
  end

  class N
    def read = [Zed.name, Zed.new.class, defined?(Zed)]
  end
end

p A.read
p A::B.read, A::C.read
p A::N.new.read
p A::Zed.decode(7), ::Zed.decode(8), ::Zed.name
