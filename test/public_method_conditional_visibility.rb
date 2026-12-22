# public_method of a method a class body makes private or protected under a
# condition: NameError where the condition held, the Method where it did not
class K
  def m = 1
  def n = 2
  def q = 3
  private def r = 4
  private :m if ENV["SPINEL_NO_SUCH_VAR"].nil?
  private :n if ENV["SPINEL_NO_SUCH_VAR"]
  protected :q if ENV["SPINEL_NO_SUCH_VAR"].nil?
  public :r if ENV["SPINEL_NO_SUCH_VAR"].nil?
end
class L < K
end

def try
  v = yield
  puts v.name.inspect
  puts v.call
rescue NameError => e
  puts e.message
end

try { K.new.public_method(:m) }
try { K.new.public_method(:n) }
try { K.new.public_method(:q) }
try { K.new.public_method(:r) }
try { L.new.public_method(:m) }
o = K.new
try { o.public_method(:m) }
try { o.public_method(:n) }
try { o.method(:m) }
