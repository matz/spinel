# The first set slot wins. A skipped declaration must leave the rest
# of the lexical and inherited lookup visible, including Object.
V = 10
class Bare < BasicObject; end
class Object
  module Middle
    V = 30 unless ::ARGV.empty?
    class ::Bare
      V = 20 if ::ARGV.size > 1
      def self.read = V
    end
  end
end
p Bare.read
class Parent
  V = 40 unless ARGV.empty?
end
class Child < Parent
  def self.read = V
end
p Child.read
class Own < Parent
  V = 50 if ARGV.size > 1
  def self.read = V
end
p Own.read
