# A private_method_defined? of a name only the run knows reads the version
# cell of a top-level def, which a class method of the same name (removed
# below) makes the query ask for. A call that may fall to a removed
# method_missing asks one too. The compiler stopped with an internal error:
# "a presence test reads the version cell ..., which no reader kept".
class A
  def method_missing(n) = "missing #{n}"
  def self.runtime(n) = p(private_method_defined?(n))
  def self.literal = p(private_method_defined?(:cm))
end
class B
  def foo = 2
  def self.cm = "cm"
end

def call_bar(o) = p(o.respond_to?(:foo), o.bar)

name = [:cm, :zz][ARGV.size]
A.runtime(name)
A.literal
def cm = puts(B.cm)
cm
A.runtime(name)
A.runtime([:zz, :cm][ARGV.size])
A.literal
call_bar(A.new)

class B
  remove_method :foo
  class << self
    remove_method :cm
  end
end
class A
  remove_method :method_missing
end
A.runtime(name)
A.literal
begin
  call_bar(A.new)
rescue NoMethodError => e
  puts e.message
end

# A module has no Object above it, and a Struct's member or an undef of the
# class's comes before Object's.
module Q
  def self.literal = p(private_method_defined?(:late))
  def self.runtime(n) = p(private_method_defined?(n))
end
S = Struct.new(:late) do
  def self.literal = p(private_method_defined?(:late))
end
class U
  def self.literal = p(private_method_defined?(:late))
end
class V
  def self.late = 2
end
late = [:late, :zz][ARGV.size]
Q.literal
Q.runtime(late)
S.literal
U.literal
def late = 1
class U
  undef_method :late
end
Q.literal
Q.runtime(late)
S.literal
U.literal

# A top-level method an alias makes.
class W
  def self.runtime(n) = p(private_method_defined?(n))
end
class X < W
  def by_alias = 2
end
def orig = 1
W.runtime([:by_alias, :zz][ARGV.size])
alias by_alias orig
class X
  undef_method :by_alias
end
W.runtime([:by_alias, :zz][ARGV.size])

# A defined? of a bare call in an instance method, before the def and after it.
class Y
  def ask = p(defined?(dq))
end
class Z
  def self.dq = 3
end
Y.new.ask
def dq = puts(Z.dq)
Y.new.ask
dq
class Z
  class << self
    remove_method :dq
  end
end
Y.new.ask
