# A private def in a module_eval that a method runs, on a class whose header writes `< Object`
class Kept < Object
  def shown = hidden
end

def define_hidden
  Kept.module_eval do
    private def hidden = "hidden"
  end
end

def ask(label)
  puts "#{label}: #{yield}"
rescue NameError => e
  puts "#{label}: #{e.class}: #{e.message}"
end

ask("before") { Kept.new.hidden }
ask("before, from inside") { Kept.new.shown }
define_hidden
ask("after") { Kept.new.hidden }
ask("after, from inside") { Kept.new.shown }
p Kept.new.respond_to?(:hidden), Kept.private_method_defined?(:hidden)

class Rooted < ::Object
  def shown = hidden
end

def install
  Rooted.module_eval do
    private def hidden = :rooted
  end
end
install
p Rooted.new.shown, Rooted.private_method_defined?(:hidden)
