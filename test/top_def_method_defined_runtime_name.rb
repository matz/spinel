# The method_defined? family asked by a name (and of a class) that only the
# run knows: a top-level def is Object's method from where it runs, at the
# visibility it has there, for every class below Object; not for a module or
# a blank slate, nor for a class that undefines the name.
class Lacks; end
class Has
  def foo = 1
end
class Blank < BasicObject; end
module Mod; end

def ask(k, n)
  [k.private_method_defined?(n), k.public_method_defined?(n), k.method_defined?(n), k.private_method_defined?(n, false)]
end
CLASSES = [Lacks, Has, Blank, Mod, Object, String]
def all(n) = CLASSES.each { |k| p [n, k, ask(k, n)] }

# before the def, after it, and after each visibility word
all(:foo)
def foo = 2
all(:foo)
all("foo")
public :foo
all(:foo)
private :foo
all(:foo)

# a def that only the run decides
if ARGV.size > 5
  def later = 1
end
all(:later)
if ARGV.empty?
  def later = 1
end
all(:later)

# one that every caller runs after
def always = 3
public def open_one = 4
def sure(k, n) = [k.private_method_defined?(n), k.method_defined?(n)]
CLASSES.each { |k| p [k, sure(k, :always), sure(k, "open_one"), sure(k, :nope)] }

# an undefined name: main's def and a builtin's method both stop there
class Gone
  def to_s = "gone"
  undef_method :to_s
  undef_method :hash
  undef_method :always
end
class Below < Gone; end
class Again < Gone
  def hash = 3
end
[Gone, Below, Again, Object].each { |k| p [k, %w[always to_s hash inspect puts].map { |n| ask(k, n) }] }

undef foo
all(:foo)

# a top-level def made protected on Object: protected, not public
def itself = 1
class Object
  protected :itself
end
def ask_prot(k, n)
  [k.public_method_defined?(n), k.protected_method_defined?(n), k.private_method_defined?(n), k.method_defined?(n)]
end
CLASSES.each { |k| p [:itself, k, ask_prot(k, "itself")] }
