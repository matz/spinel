# public_method on a boxed receiver the capture does not split on (an element, a method's result), and on a class
# with no def of its own, asks each class's visibility where it runs: a word or a def under a condition counts
# only if it ran, and a public that did not run leaves the method private.
class Sym
  def a = 1
  private :a if ARGV.empty?
end
class SymOff
  def b = 2
  private :b if ARGV.size == 9
end
class DefOff
  if ARGV.size == 9
    private def c = 3
  end
end
class PubOff
  private def d = 4
  public :d if ARGV.size == 9
end
class PubRun
  private def e = 5
  public :e if ARGV.empty?
end
class Prot
  def g = 7
  protected :g if ARGV.empty?
end
class Plain
  def h = 8
  private :h if ARGV.size == 9
end
class Child < Plain; end

def t(label)
  puts "#{label}: #{yield}"
rescue NameError => e
  puts "#{label}: #{e.message} (#{e.receiver.class})"
end
def pass(v) = v

a = [Sym.new, 1]
b = [SymOff.new, 1]
c = [DefOff.new, 1]
d = [PubOff.new, 1]
e = [PubRun.new, 1]
g = [Prot.new, 1]
t("run") { a[ARGV.size].public_method(:a).call }
t("not run") { b[ARGV.size].public_method(:b).call }
t("def not run") { c[ARGV.size].public_method(:c).call }
t("public not run") { d[ARGV.size].public_method(:d).call }
t("public run") { e[ARGV.size].public_method(:e).call }
t("protected") { g[ARGV.size].public_method(:g).call }
k = [Plain.new, Child.new][1]
t("inherited not run") { k.public_method(:h).call }
r = pass([SymOff.new, 1][ARGV.size])
t("method result") { r.public_method(:b).call }
