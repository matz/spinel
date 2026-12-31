# A script that defines a method of a builtin class again: compiled code
# keeps the builtin method, so the definition is an error, whether the
# kernel calls the method or not (docs/design.md, section 5.1). CRuby takes
# each one, so the answer is in the .expected file.

def tried
  yield
  puts "defined"
rescue NotImplementedError => e
  puts e.message
end

# its own methods, those of a superclass or a module, and private ones
tried { class String; def upcase = "u"; end }
tried { class Integer; def +(o) = 42; end }
tried { class Array; def tap = 1; end }
tried { class Object; def ==(o) = true; end }
tried { class BasicObject; def initialize = nil; end }
tried { module Kernel; def format(*) = "f"; end }
tried { module Enumerable; def map = []; end }
tried { module Comparable; def clamp(*) = 1; end }
tried { class Object; def method_missing(name, *) = name; end }
# a method of a module is in front of the ones each object has
tried { module Enumerable; def to_s = "e"; end }
tried { def format(*) = "f" }
tried { eval("def puts(*) = nil", TOPLEVEL_BINDING) }
# the class side
tried { def String.new(*) = "n" }
tried { class << File; def read(*) = "r"; end }
tried { def Array.name = "n" }
tried { Time.define_singleton_method(:now) { 1 } }
tried { class << Process::Status; def wait(*) = 1; end }
tried { class Process::Status; def success? = true; end }
# the other ways to the same end
tried { String.define_method(:upcase) { "u" } }
tried { String.class_eval { def upcase = "u" } }
tried { class String; alias upcase downcase; end }
tried { class String; alias_method :size, :hash; end }
tried { class Thread; attr_accessor :name; end }
tried { class String; undef upcase; end }
tried { class String; remove_method :upcase; end }
module Loud
  def upcase = "loud"
  def tap = "tap"
end
tried { String.prepend(Loud) }
tried { String.include(Loud) }
module Added; end
String.include(Added)
tried { module Added; def then = 1; end }
# one value of a builtin class
word = +"a"
tried { def word.upcase = "u" }
tried { word.extend(Loud) }
p word.upcase, "b".upcase, 1 + 2, [3].tap { |a| p a }, format("%d", 4), File.exist?("/")

# a name that the class does not have, and a method behind the ones it has
class String
  def shout = upcase + "!"
  alias old_upcase upcase
  attr_reader :mark
  remove_method :shout
  def shout = old_upcase + "!!"
end
module Behind
  def upcase = "behind"
  def whisper = downcase
end
class String; include Behind; end
class Object; def upcase = "of an object"; end
module Enumerable; def second = first(2).last; end
class Integer; def self.new = 0; end
p "a".shout, "B".whisper, "c".upcase, Object.new.upcase, [1, 2].second, Integer.new

# the hooks that do nothing
class Class; def inherited(k) = (puts "inherited #{k}" if k.name); end
class Module; def method_added(name) = super; end

# a class of the script, also under a builtin one, one object, a refinement
class Note
  def initialize = @n = 1
  def to_s = "note"
  def ==(o) = true
  def method_missing(name, *) = name
  def respond_to_missing?(name, *) = name == :any
  def self.name = "N"
end
class Title < String
  def upcase = "title"
end
one = Object.new
def one.to_s = "one"
module Local
  refine(String) { def upcase = "local" }
end
using Local
puts Note.new, Note.new == 1, Note.new.any, Note.name, Title.new("a").upcase, one, "a".upcase
