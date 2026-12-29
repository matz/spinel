# What respond_to?, defined?, method_defined?, a name list and method answer
# for a method a later body undefines, ahead of the undef and after it
class Row < Array; end
class Wide < Row; end
class Word < String; end
class Up
  def word = 1
end
class Mid < Up; end
class Low < Mid; end
class Own < Up
  private def word = 2
end

def ask(o)
  p o.respond_to?(:sort), o.respond_to?(:sort, true), defined?(o.sort)
  p o.respond_to?(:word), defined?(o.word)
end

def owner(o)
  p o.method(:upcase).owner
rescue NameError => e
  puts e.class, e.message
  p e.name
end

def classes
  p Row.method_defined?(:sort), Wide.public_method_defined?(:sort), Array.method_defined?(:sort)
  p Mid.method_defined?(:word), Low.method_defined?(:word), Up.method_defined?(:word)
  p Mid.instance_methods.include?(:word), Low.new.methods.include?(:word), Mid.instance_methods(false)
  p Own.method_defined?(:word)
end

def guarded(o) = o.respond_to?(:sort) ? o.sort : :none

def all
  [Row.new([2, 1]), Wide.new([4, 3]), [6, 5], Mid.new, Low.new, Up.new, Own.new, 7, nil].each do |o|
    ask(o)
    p guarded(o)
  end
  classes
end

r = Row.new([2, 1])
p r.respond_to?(:sort)
all
w = Word.new("ab")
owner(w)
owner("s")
class Row
  undef_method :sort
end
class Word
  undef_method :upcase
end
if ARGV.empty?
  class Mid
    undef_method :word
  end
end
class Own
  undef_method :word
end
p r.respond_to?(:sort)
all
owner(w)
owner("s")
