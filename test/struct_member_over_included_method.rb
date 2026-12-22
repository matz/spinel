# A Struct's or a Data's own member answers ahead of an included module's method of its name.
module Named
  def a = :mod
  def a=(value)
    puts "module writer"
  end
end

Block = Struct.new(:a) { include Named }
x = Block.new(1)
x.a = 2
p x.a

Later = Struct.new(:a)
Later.include(Named)
p Later.new(3).a

Reopened = Struct.new(:a)
class Reopened
  include Named
end
p Reopened.new(4).a

Keywords = Struct.new(:a, :b, keyword_init: true) { include Named }
p Keywords.new(a: 5, b: 6).a

module Nested
  include Named
end
Through = Struct.new(:a) { include Nested }
p Through.new(7).a

Value = Data.define(:a) { include Named }
value = Value.new(a: 8)
p value.a
value.a = 9
p value.a

# The members of a superclass stand behind the subclass's module.
class Sub < Struct.new(:a)
  include Named
end
p Sub.new(10).a

Base = Struct.new(:a)
class Child < Base
  include Named
end
p Child.new(11).a, Base.new(12).a

# A def of the class's own replaces the member, and its super reaches the module.
Own = Struct.new(:a) do
  include Named
  def a = [:own, super]
end
p Own.new(13).a

module Wrapped
  def a = [:wrapped, super]
end
Prepended = Struct.new(:a) do
  include Named
  prepend Wrapped
end
p Prepended.new(14).a

# A member the class body removes or undefines leaves the module's method to answer.
Removed = Struct.new(:a) { include Named; remove_method :a }
p Removed.new(15).a
RemovedFirst = Struct.new(:a, :b) { remove_method :b, :a; include Named }
p RemovedFirst.new(16).a
RemovedWriter = Struct.new(:a) { include Named; remove_method :a= }
y = RemovedWriter.new(17)
y.a = 18
p y.a
Gone = Data.define(:a) { include Named; remove_method :a }
p Gone.new(a: 19).a

# An alias written before the include names the member.
Aliased = Struct.new(:a) do
  alias z a
  include Named
end
p Aliased.new(20).z

# A removal whose name is no literal, or that is sent, may be of any member: the module's method answers.
DROPPED = :a
S1 = Struct.new(:a, :b) { include Named; remove_method(*[:a]) }
S2 = Struct.new(:a, :b) { include Named; remove_method(*%i[a b]) }
S3 = Struct.new(:a, :b) { include Named; remove_method DROPPED }
S4 = Struct.new(:a, :b) { include Named; name = :a; remove_method name }
S5 = Struct.new(:a, :b) { include Named; send(:remove_method, :a) }
S6 = Struct.new(:a, :b) { include Named; send(:remove_method, DROPPED) }
S7 = Struct.new(:a, :b) { include Named; remove_method "a".to_sym }
p [S1, S2, S3, S4, S5, S6, S7].map { |s| s.new(1, 2).a }

R1 = Struct.new(:a)
class R1
  include Named
  remove_method DROPPED
end
R2 = Struct.new(:a)
class R2
  include Named
  name = :a
  remove_method name
end
R3 = Struct.new(:a)
class R3
  include Named
  send(:remove_method, DROPPED)
end
R4 = Struct.new(:a)
class R4
  include Named
  remove_method "a".to_sym
end
p [R1, R2, R3, R4].map { |s| s.new(1).a }

# An alias a module inherits from one it includes still names the module's method.
module Leaf
  def a = :leaf
  alias z a
end
module Container
  include Leaf
end
Inherited = Struct.new(:a) { include Container }
p Inherited.new(21).z

# A removal in a method that never runs removes nothing.
Kept = Struct.new(:a) do
  include Named
  def self.drop = remove_method(:a)
end
p Kept.new(22).a
Held = Struct.new(:a)
class Held
  include Named
  def self.drop
    undef_method :a
  end
end
p Held.new(23).a

# A removal in a define_method block that never runs is no removal.
module Keeps; def a = :mod; end
Single = Struct.new(:a) do
  include Keeps
  define_singleton_method(:zap) { remove_method :a }
end
Sent = Struct.new(:a) do
  include Keeps
  define_method(:zap) { self.class.send(:remove_method, :a) }
  define_method(:zip) { remove_method :a }
  define_singleton_method(:zop) { send(:remove_method, :a) }
end
p Single.new(7).a, Sent.new(7).a

# An undef of a computed name may take the member.
Undone = Struct.new(:a) do
  include Keeps
  name = :a
  undef :"#{name}"
end
p((begin
     Undone.new(7).a == 7
   rescue NoMethodError
     false
   end))
