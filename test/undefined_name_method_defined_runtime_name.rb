# The method_defined? family asked by a name only the run knows, of a class
# whose chain undefines the name: false from where the undef runs, and as
# before it until then.
def foo = 1
def ask(k, n) = [k.method_defined?(n), k.private_method_defined?(n)]
def show(*ks) = ks.each { |k| p [k, %w[foo bar hash to_s].map { |n| ask(k, n) }] }

# asked before the undef, after it, and after a def that follows it
class Late
  def bar = 1
end
class Below < Late; end
show(Late, Below)
class Late
  undef_method :hash
  undef_method :foo
end
show(Late, Below)
class Late
  def hash = 1
  undef_method :bar
end
show(Late, Below)
class Below
  def foo = 2
  private :foo
end
show(Late, Below)

# undefs that only the run decides
class Cond
  def bar = 1
end
if ARGV.empty?
  class Cond
    undef_method :hash
    undef_method :bar
  end
end
if ARGV.size > 3
  class Cond
    undef_method :to_s
    undef_method :foo
  end
end
show(Cond)

# inherit=false on a subclass whose chain undefines an inherited method late
class ParentMark
  def marker = 1
end
class ChildMark < ParentMark; end
def ask_own(k, n)
  [k.method_defined?(n), k.method_defined?(n, false), k.public_method_defined?(n, false)]
end
p [:before, ask_own(ParentMark, "marker"), ask_own(ChildMark, "marker")]
class ChildMark
  undef_method :marker
end
p [:after, ask_own(ParentMark, "marker"), ask_own(ChildMark, "marker")]
