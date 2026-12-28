# A builtin's method called on self, which a class below undefines in a later body: that class has the method until the
# undef has run, and none after it.
def try
  p yield
rescue NameError => e
  puts e.class, e.message
end

class Row < Array
  def sorted = sort
  def ordered = self.sort
  def head(n) = first(n)
end
class Low < Row; end
class Lower < Low; end
def all
  try { Low.new([2, 1]).sorted }
  try { Low.new([2, 1]).ordered }
  try { Lower.new([2, 1]).ordered }
  try { Row.new([2, 1]).ordered }
end
all
class Low
  undef_method :sort
end
all

# An undef that does not run undefines nothing; one that does counts from there on.
class Kept < Row; end
if ARGV.size > 5
  class Kept
    undef first
  end
end
try { Kept.new([4, 5]).head(1) }
class Gone < Row; end
try { Gone.new([4, 5]).head(1) }
class Gone
  undef first
end
try { Gone.new([4, 5]).head(1) }

# Undefined by the class between, and by the class itself, each in its own later body.
class Table < Hash
  def names = keys
end
class Mid < Table; end
class End < Mid; end
try { End.new.names }
class End
  undef_method :keys
end
try { End.new.names }
try { Mid.new.names }
class Mid
  undef_method :keys
end
try { End.new.names }
try { Mid.new.names }
try { Table.new.names }
