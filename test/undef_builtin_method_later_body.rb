# A later body of a class undefines a builtin's method the class inherits:
# the calls ahead of it are the builtin's, those after it find none
class Row < Array
  def bare = sort
  def dotted = self.sort
end
class Wide < Row; end
class Word < String
  def bare = upcase
end
class Tab < Hash; end
class Plain
  def bare = to_s
end

def t
  x = yield
  p x.is_a?(String) ? x.sub(/0x\h+/, "") : x
rescue NameError => e
  puts e.class, e.message.sub(/0x\h+/, "")
end

def all
  [Row, Wide].each do |k|
    o = k.new([2, 1])
    t { o.sort }
    t { o.bare }
    t { o.dotted }
    t { o.public_send(:sort) }
    t { o.first }
  end
  t { Word.new("ab").upcase }
  t { Word.new("ab").bare }
  t { Tab.new.keys }
  t { Tab.new.values }
  t { Plain.new.bare }
end

r = Row.new([4, 3])
t { r.sort }
t { [r, [9, 8]].map(&:sort) }
all
class Row
  undef_method :sort
end
class Word
  undef upcase, downcase
end
class Tab
  undef_method :keys, :values
end
class Plain
  undef_method :to_s
end
t { r.sort }
t { r.sort { |a, b| b <=> a } }
t { [r, [9, 8]].map(&:sort) }
t { [9, 8].sort }
t { Word.new("AB").downcase }
all
class Wide
  def sort = :below
end
all
class Row
  def sort = :own
end
t { r.sort }
all
