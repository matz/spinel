# A subclass of a builtin that defines a method of the builtin's name and
# undefines it: NoMethodError, also where the receiver may be of a class below
class Row < Array
  def sort = [:own]
  undef_method :sort
end
class Wide < Row; end
class Word < String; end
class Long < Word; end
class Tab < Hash; end

def t
  p yield
rescue NoMethodError => e
  puts e.message
end

t { Row.new([2, 1]).sort }
t { Wide.new([2, 1]).sort }
t { [2, 1].sort }
[Row.new([2, 1]), [4, 3]].each { |x| t { x.sort } }

t { Word.new("ab").upcase }
class Word
  def upcase = "own"
end
t { Word.new("ab").upcase }
class Word
  undef_method :upcase
end
t { Word.new("ab").upcase }
t { Long.new("ab").upcase }
[Word.new("ab"), "zz"].each { |x| t { x.upcase } }

class Tab
  def keys = [:own]
  undef keys
end
x = Tab.new
t { x.keys }
t { x.keys() }
t { x.size }
