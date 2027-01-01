# Compiled code asks an object for its class, or for an ivar, where a test has
# already told what the object is: one of a compiled class, of a builtin one,
# and of a script's class under a builtin one.
def t(n)
  puts "#{n}| #{yield.inspect}"
rescue StandardError, NotImplementedError => e
  puts "#{n}| #{e.class} #{e.message}"
end
def with(o) = (o.instance_variable_set(:@v, 7); o)

class Stack < Array; include Comparable; end
class Conf < Hash; end
class Name < String; end

[FxHeld.new(1), FxHeld.new("b"), FxHeldError.new("a"), [1, 2], { a: 1 }, "ab".dup, 3, nil,
 with(Stack.new([1, 2])), Stack.new, with(Conf.new), with(Name.new("abc"))].each { |x|
  t("held #{x.class}") { FxNarrowed.held(x) }
  t("told #{x.class}") { FxNarrowed.told(x) }
}
t("warm") { FxNarrowed.warm }
