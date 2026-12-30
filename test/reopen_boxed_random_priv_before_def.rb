class Random
  private :to_s
end

class Random
  def to_s = "x"
end

r = [Random.new(1), 2][ARGV.size]
p [:split_priv_before_def, r.to_s]
