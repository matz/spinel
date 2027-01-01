# A hash of the program's that raises, or answers nil, stops the Hash that asks it for a key.
class P
  def hash = raise("no")
  def eql?(o) = true
end
begin; p({P.new => 1}.size); rescue => e; puts e.message; end
begin; p [P.new, P.new].uniq.size; rescue => e; puts e.message; end
class Q
  def hash = nil
end
begin; p({Q.new => 1}.size); rescue => e; puts e.class, e.message; end
class R
  def hash; end
  def eql?(o) = raise("eq")
end
begin; p({R.new => 1}.size); rescue => e; puts e.class, e.message; end
class T
  def hash = 1
  def eql?(o) = raise("eq")
end
begin; p({T.new => 1, T.new => 2}.size); rescue => e; puts e.class, e.message; end
