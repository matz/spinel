# const_get with a name made at run time, on a class that includes under a
# condition the module holding the constant, finds it where the include ran.
module V
  class PresenceValidator; end
  LIMIT = 3
  module CM
    def find(k) = const_get("#{k.to_s.capitalize}Validator")
    def lim(n) = const_get(n)
  end
  def self.included(base) = base.extend(CM)
end
class Person
  include V if ARGV.size < 5
end
class Other
  extend V::CM
end
p Person.find(:presence)
p Person.lim(:LIMIT)
begin
  p Other.find(:presence)
rescue NameError => e
  p e.message
end
k = Class.new { include V if ARGV.size > 4 }
begin
  p k.find(:presence)
rescue NoMethodError => e
  p e.name
end
class P2
  extend V::CM
  include V if ARGV.size > 4
end
begin
  p P2.find(:presence)
rescue NameError => e
  p e.message
end
