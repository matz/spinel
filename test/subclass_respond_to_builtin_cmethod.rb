# A class below a builtin one responds to the builtin's class methods, asked
# by a name or a class known when the program runs.
class Text < String; end
class Deep < Text; end
class Fault < StandardError; end
class Key < KeyError; end
class List < Array; end
class Moment < Time; end
class Point < Struct.new(:x, :y); end
Pair = Struct.new(:a, :b)
Fact = Data.define(:w)
class Plain; end
module Mod; end

NAMES = [:try_convert, :exception, :[], :now, :members, :keyword_init?, :define, :new, :absent]
def ask(k, n, all = false) = k.respond_to?(n, all)
[Text, Deep, Fault, Key, List, Moment, Point, Pair, Fact, Plain, Mod].each do |k|
  puts "#{k.name}: #{NAMES.select { |n| ask(k, n) }.inspect}"
end
p Text.respond_to?(:try_convert), Deep.respond_to?("try_convert"), Moment.respond_to?(:now), Plain.respond_to?(:now)

# the literal name on a class held in a parameter guards the call
def fields(k) = k.respond_to?(:members) ? k.members : :none
def fault(k) = k.respond_to?(:exception) ? k.exception("boom").message : :none
p fields(Point), fields(Text), fault(Fault), fault(Point)

# a name taken away, or made private, on the subclass
class Gone < Struct.new(:x)
  class << self
    undef_method :members
  end
end
class Shut < String
  class << self
    private :try_convert
  end
end
class ShutBelow < Shut; end
class Open < Shut
  public_class_method :try_convert
end
p ask(Gone, :members), ask(Gone, :members, true), ask(Gone, :[]), Gone.respond_to?(:members)
[Shut, ShutBelow, Open].each { |k| p [ask(k, :try_convert), ask(k, :try_convert, true)] }
p Shut.respond_to?(:try_convert), Shut.respond_to?(:try_convert, true), Open.respond_to?(:try_convert)

# one of the program's own in its place
class Own < Struct.new(:x)
  def self.members = [:mine]
end
p ask(Own, :members), fields(Own)
