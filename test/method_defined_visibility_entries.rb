# Repeating the inherited visibility installs no local method. A change
# creates a forwarding entry, even if a later word changes it back.
class Parent
  def run = 1
end
class Same < Parent
  public :run
end
class Changed < Parent
  private :run
  public :run
end

if Same.public_method_defined?(:run, false)
  raise "unexpected local method"
end
p Same.public_method_defined?(:run, false)
p Same.public_method_defined?(:run, true)
p Changed.public_method_defined?(:run, false)

# A builder installs its own accessors before its block runs. A word
# naming a different method can still refer to an inherited method.
Row = Struct.new(:key) do
  public :key, :key=
  private :puts
end
Value = Data.define(:puts) do
  public :puts
  private :print
end
class Child < Struct.new(:puts)
  public :puts
end

if Row.private_method_defined?(:puts, false)
  raise "unexpected local puts"
end
p Row.private_method_defined?(:puts, false)
p Row.private_method_defined?(:puts, true)
p Row.public_method_defined?(:key=, false)
p Value.public_method_defined?(:puts, false)
p Value.private_method_defined?(:print, false)
p Child.public_method_defined?(:puts, false)

def check(name, inherit)
  p Row.private_method_defined?(name, inherit)
  p Value.public_method_defined?(name, inherit)
end
check(:puts, false)
check(:puts, true)

# A later change must not affect the earlier lookup of Same.run.
class Same
  private :run
end
p Same.private_method_defined?(:run, false)
p Same.private_method_defined?(p(:run), false)

class Array
  public :length
end
p Array.public_method_defined?(:length, false)

Operators = Struct.new(:[]=, :field) do
  public :[]=, :field=
end
p Operators.public_method_defined?(p(:[]=), false)
p Operators.public_method_defined?(p(:field=), false)

Removed = Struct.new(:puts) do
  remove_method :puts
end
class AfterRemoval < Removed
  private :puts
end
p AfterRemoval.private_method_defined?(:puts, false)
p AfterRemoval.private_method_defined?(p(:puts), false)
p AfterRemoval.private_method_defined?(:puts, true)
