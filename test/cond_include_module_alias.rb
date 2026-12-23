# An alias a module makes of its own def, the module included under a
# run-time condition: the class answers the alias where the include ran.
module Esc
  def un(s) = s + "!"
  alias un2 un
  alias_method :un3, :un
end
class K
  include Esc if ARGV.empty?
  extend Esc
end
p K.un("a")
p K.un2("a")
p K.new.un2("b")
p K.new.un3("c")
class L
  include Esc if ARGV.size > 99
end
begin
  L.new.un2("d")
rescue NoMethodError => e
  p e.name
end
p L.new.respond_to?(:un3)
class Plain
  include Esc
end
p Plain.new.un2("e")
