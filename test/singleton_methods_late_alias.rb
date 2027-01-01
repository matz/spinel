# singleton_methods(false) of a class that extends Enumerable lists the class's own alias of a method of Enumerable's
# once the alias is made, here after a call through a variable.
class After
  extend Enumerable
  def self.each = yield(1)
end
p [After, 1][0].map { |x| x + 1 }, After.singleton_methods(false)
class After
  class << self
    alias late_map map
  end
end
p After.late_map { |x| x + 3 }, After.singleton_methods(false).sort
