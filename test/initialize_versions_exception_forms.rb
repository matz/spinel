# An exception class's constructions run the initialize version in effect
# where they run: `E.exception`, `E.send(:new)`, `k.exception` and
# `raise k` / `raise k, m` on a Class value, `raise E` in a method, a
# subclass that inherits the versions, and two in one statement. The
# constructor alone ran the last version.
class E < StandardError
  def initialize(m = "a") = super("1" + m)
end
class G < E; end
class F < StandardError; end
k = [E, F][ARGV.size]
def r0 = raise(E)
def r1 = raise(E, "m")
f = -> do
  a, b = E.exception.message, E.send(:new).message
  [a, b, k.exception.message, k.exception("x").message, (raise k, "m" rescue $!.message), (raise k rescue $!.message),
   (r0 rescue $!.message), (r1 rescue $!.message), G.exception.message, (raise G rescue $!.message), E.new("y").message]
end
p f.()
class E; def initialize(m = "b") = super("2" + m); end
p f.()
