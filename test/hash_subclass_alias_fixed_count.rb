# An alias of a Hash method of a fixed count in a Hash subclass, called on
# a value of more than one class, passes its arguments to the builtin one
# by one.
class Hwia < Hash
  alias_method :include?, :key?
  alias_method :has?, :member?
  alias_method :regular_reader, :[]
  alias_method :regular_writer, :store
  alias_method :regular_delete, :delete
  alias_method :regular_store, :[]=
end

h = Hwia.new
h["a"] = 1
x = [h, [1, "a"], "abc"][ARGV.size]
p x.include?("a")
p x.include?("b")
p h.has?("a")
p x.regular_reader("a")
p x.regular_writer("c", 3)
p x.regular_delete("a")
p x.regular_store("d", 4)
p h
y = [h, "abc"][ARGV.size]
p y.include?("c")
