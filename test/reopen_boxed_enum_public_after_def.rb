# Visibility changes for a method already defined in the same or an earlier
# reopening preserve the boxed override once established ahead of calls.
class Random
  def to_s = "custom_rng"
  private :to_s
  public :to_s
end

class Random
  def rand = 77
  private :rand
end

class Enumerator
  def size = 99
  private :size
end

class Enumerator
  public :size
end

class Enumerator
  def peek = :custom
end

class Enumerator
  public :peek
end

e = [[1, 2].each, 2][ARGV.size]
p e.size
p e.peek

r = [Random.new(1), "s"][ARGV.size]
p r.to_s
begin
  p r.rand
rescue NoMethodError => ex
  p ex.class
end
p r.send(:rand)
