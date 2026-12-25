# The program's own define_singleton_method, made by an alias or a
# define_method, is called.
class ByAlias
  def mine(name) = [:alias, name]
  alias define_singleton_method mine
  def run = define_singleton_method(:q)
end
class ByDefine
  define_method(:define_singleton_method) { |name| [:define_method, name] }
  def run = define_singleton_method(:q)
end
p ByAlias.new.run, ByDefine.new.run
