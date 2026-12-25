# A send, __send__ or public_send that an alias, an alias_method or a
# define_method of the program's makes is called, not read as Kernel's.
class ByAlias
  def mine(*) = :alias
  alias send mine
  def run = send(:define_singleton_method, :q)
end
class ByAliasMethod
  def mine(*) = :alias_method
  alias_method :__send__, :mine
  def run = __send__(:define_singleton_method, :q)
end
class ByDefine
  define_method(:public_send) { |*args| :define_method }
  def run = public_send(:define_singleton_method, :q)
end
p ByAlias.new.run, ByAliasMethod.new.run, ByDefine.new.run
