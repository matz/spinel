# An object's own define_singleton_method that an alias or a define_method makes, given a name every object has
class ByAlias
  def mine(name, &b) = [name, b.call]
  alias define_singleton_method mine
  def run = define_singleton_method(:to_s) { 7 }
end
class ByDefiner
  define_method(:define_singleton_method) { |name, &b| [name, b.call] }
  def run = define_singleton_method(:inspect) { 8 }
end
p ByAlias.new.run, ByDefiner.new.run
