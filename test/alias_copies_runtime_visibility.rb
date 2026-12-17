# An alias of a method a visibility word under a condition made private takes
# the visibility the original has where the alias runs, as its own.
class K
  def orig = :orig
  private :orig if ARGV.size < 100
  alias copy orig
  def via = copy
end
p((K.new.orig rescue :priv))
p((K.new.copy rescue :priv))
p K.new.via
p K.private_method_defined?(:copy)
p K.new.respond_to?(:copy)
class J
  def orig = :orig
  private :orig if ARGV.size > 100
  alias copy orig
end
p((J.new.copy rescue :priv))
class L
  def orig = :orig
  private :orig if ARGV.size < 100
  alias copy orig
  public :orig
  def go = [copy, orig]
end
p((L.new.copy rescue :priv))
p L.new.orig, L.new.go
p L.private_method_defined?(:copy), L.public_method_defined?(:orig)
class M
  def orig = :orig
  private :orig if ARGV.size < 100
  alias copy orig
  public :copy if ARGV.size < 50
end
p((M.new.copy rescue :priv))
p((M.new.orig rescue :priv))
p M.new.respond_to?(:copy)
p((M.new.public_send(:copy) rescue $!.class))
