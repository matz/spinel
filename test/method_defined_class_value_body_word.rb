# method_defined? of a class held in a variable follows a visibility word
# that a method body runs
class Par
  def tok = "par"
  def two = "two"
  def self.hide = private(:tok)
  def self.show = public(:tok)
end
class Kid < Par; end
class Own < Par
  def tok = "own"
end
def ask(n) = [Par, Kid, Own].map { |k| [k.method_defined?(n), k.private_method_defined?(n)] }
p ask(:tok), ask(:two)
Par.hide
p ask(:tok), ask(:two)
Par.show
p ask(:tok)

# of a module's method, in the classes that include it
module Mod
  def mt = "mt"
  def self.close = private(:mt)
end
class Inc; include Mod; end
def ask2(n) = [Mod, Inc].map { |k| k.public_method_defined?(n) }
p ask2(:mt)
Mod.close
p ask2(:mt)

# a word of the subclass's own stands
class Sub < Par
  private :tok
end
Par.show
p [Par, Sub].map { |k| k.private_method_defined?(ARGV.empty? ? :tok : :two) }

# behind a mixin that may not have run
module Mix
  def bt = "mix"
end
class Back
  def bt = "back"
  def self.shut = private(:bt)
end
class Front < Back; end
class Front; include Mix if ARGV.size > 5; end
p [Back, Front].map { |k| k.method_defined?(ARGV.empty? ? :bt : :two) }
Back.shut
p [Back, Front].map { |k| k.method_defined?(ARGV.empty? ? :bt : :two) }

# the same, where the query names the method
p Front.method_defined?(:bt), Front.private_method_defined?(:bt), Front.new.respond_to?(:bt)
