# A method undefined, called, and defined again after the call: the call
# finds none, not the later def
class Plain
  def w = :first
  undef_method :w
end
class Below < Plain; end
class Row < Array
  undef_method :sort
end
class Word < String
  def upcase = "own"
  undef upcase
end
class Tab < Hash
  undef_method :keys
end

def t
  p yield
rescue NoMethodError => e
  puts e.message
end

def later = t { Plain.new.w }

t { Plain.new.w }
t { Below.new.w }
later
o = Plain.new
t { o.w }
r = Row.new([2, 1])
t { r.sort }
t { Word.new("ab").upcase }
t { Tab.new.keys }

class Plain
  def w = :again
end
class Row
  def sort = [:again]
end
class Word
  def upcase = "again"
end
class Tab
  def keys = [:again]
end

t { Plain.new.w }
t { Below.new.w }
later
t { o.w }
t { r.sort }
t { Word.new("ab").upcase }
t { Tab.new.keys }

class Plain
  undef_method :w
end
t { o.w }
class Plain
  def w = :third
end
t { o.w }
later
