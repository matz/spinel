# spinel: not-cruby
# A module mixed into Regexp that overrides a method of Object: codegen
# answers these by itself for a Regexp, so the call raises (a divergence:
# CRuby runs the module's method). A boxed value of another class is as ever.
module Hi
  def frozen? = "F"
  def class = "C"
  def respond_to?(*args) = "R"
  def extra = frozen?
end
class Regexp
  include Hi
end

def t
  p yield
rescue NotImplementedError => e
  puts e.message
end

t { /ab/.frozen? }
t { /ab/.class }
t { /ab/.extra }
x = [/ab/, 1][ARGV.size]
t { x.frozen? }
t { x.respond_to?(:source) }
y = [1, /ab/][ARGV.size]
t { [y.frozen?, y.class, y.respond_to?(:succ)] }

# the arguments run before the raise, and once where the value is no Regexp
def arg = (puts("arg"); :succ)
t { x.respond_to?(arg) }
t { y.respond_to?(arg) }

# a class method's self is the class, which the module is not mixed into
class Regexp
  def self.check = respond_to?(:check)
end
p Regexp.check

# in a method of the module too
module Hi
  def mine = self.class
end
class Regexp
  include Hi
end
t { /ab/.mine }

# each operand runs in turn, a `&` operand last
def block_of = (puts("block"); proc { puts "never" })
t { /ab/.respond_to?(puts("first") || :source, [puts("second")], &block_of) }
t { x.respond_to?(puts("third") || :source, &block_of) }
