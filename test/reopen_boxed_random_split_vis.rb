module HelperMod
  def helper = 1
  module_function :helper
end

class Random
  def to_s = "x"
  private :to_s
end

class Random
  public :to_s
end

r = [Random.new(1), 2][ARGV.size]
p [:split, r.to_s]
