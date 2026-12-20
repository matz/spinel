class Parent
  def f = 1
  private def hidden = 2
  protected def shared = 3
end
class Child < Parent
  def own = 4
end

def receiver
  p :receiver
  Child
end

def inherit(value)
  p :flag
  GC.start
  value
end

p receiver.method_defined?(p(:f), inherit(false))
p Child.private_method_defined?(p("hidden"), inherit(true))
p Child.protected_method_defined?(p(:shared), inherit(0))
p receiver.public_method_defined?(p("own"), inherit(nil))
p Child.method_defined?(p(:f), *[inherit(false)])

name = +"missing"
p Child.method_defined?(name, (name.replace("f"); true))
p Child.method_defined?(name, (name = "missing"; true))

class Name
  def to_str
    p :convert
    "f"
  end
end
p Child.method_defined?(Name.new, inherit(true))
begin
  p receiver.method_defined?(p(nil), *[false, true])
rescue ArgumentError => error
  p error.message
end
begin
  p Child.method_defined?(ARGV.empty? ? nil : "f", inherit(false))
rescue TypeError => error
  p error.message
end

flag = false
name = :later
p Child.method_defined?(name, flag)
class Child
  def later = 5
  public :f
end
p Child.method_defined?(name, flag)
p Child.method_defined?(p(:f), flag)
class Child
  private :f
end
p receiver.private_method_defined?(p(:f), flag)

module Mixed
  protected def hidden = 6
end
class Child
  prepend Mixed
  private :hidden
  remove_method :later
end
p Child.protected_method_defined?(p(:hidden), flag)
p Child.protected_method_defined?(p(:hidden), !flag)
p Child.method_defined?(name, flag)

class Other < Parent
  private :hidden
  include Mixed
  protected :hidden
end
p Other.protected_method_defined?(p(:hidden), flag)

class Leaf < Other
  protected :hidden
end
p Leaf.protected_method_defined?(p(:hidden), flag)

class Source
  def event = 1
  def self.hide = private :event
  hide
end
class Forward < Source
  public :event
  public :event
end
p Forward.public_method_defined?(p(:event), flag)

Record = Struct.new(:puts) do
  private :puts
end
p Record.private_method_defined?(p(:puts), flag)

begin
  k = ARGV.empty? ? nil : Child
  k.method_defined?(p(:own), inherit(false))
rescue NoMethodError => error
  p error.class, error.args
end

# A complete Ruby name can contain a NUL after an existing method name.
class BinaryName
  def to_str = "own\0suffix"
end
p receiver.method_defined?(BinaryName.new, inherit(false))
p Child.public_method_defined?(:"own\0suffix", inherit(false))
p Child.method_defined?(*["own\0", false])
if Child.method_defined?("own\0suffix", false)
  p :prefix
else
  p :absent
end
