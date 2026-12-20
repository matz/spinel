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

# A conditional change creates an own entry only if it runs. A later
# public word restores visibility without removing an existing entry.
class Source
  def event = 1
end
class Skipped < Source
  private :event unless ARGV.empty?
  public :event
end
class Applied < Source
  private :event if ARGV.empty?
  public :event
end
class ChangedAfterRepeat < Source
  public :event if ARGV.empty?
  private :event
end
def query_event(klass, name, inherit)
  p klass.public_method_defined?(name, inherit)
end
p Skipped.public_method_defined?(:event, false)
p Applied.public_method_defined?(:event, false)
p Skipped.method_defined?(p(:event), false)
p Applied.method_defined?(p(:event), false)
query_event(Skipped, "event", false)
query_event(Applied, "event", false)
query_event(Skipped, "event", true)
query_event(Applied, "event", true)
def private_event(klass, name)
  p klass.private_method_defined?(name, false)
end
private_event(ChangedAfterRepeat, :event)
