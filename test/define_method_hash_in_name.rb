# A method define_method or define_singleton_method names with a `#` is
# listed, defined and answered as any other; the compiler's own `#` names
# stay hidden.
class T
  define_method(:"test_a#b") { 1 }
  define_method(:test_plain) { 2 }
  def each_twice = yield(2)
  alias_method :twice, :each_twice
  def hidden = 4
  alias hide hidden
  def hidden = 5
  if ARGV.empty?
    def cond = 6
  else
    def cond = 7
  end
end
class U
  define_singleton_method(:"s#m") { 9 }
end
p T.public_instance_methods(false).sort
p T.instance_methods(false).sort
p T.new.public_send(:"test_a#b")
p T.method_defined?(:"test_a#b"), T.public_method_defined?(:"test_a#b")
p T.new.respond_to?(:"test_a#b"), T.new.respond_to?(:"test_a#c")
p T.new.methods.grep(/#/).sort
p U.singleton_methods.sort, U.respond_to?(:"s#m"), U.send(:"s#m")
p T.new.each_twice { |x| x }, T.new.hide, T.new.cond
