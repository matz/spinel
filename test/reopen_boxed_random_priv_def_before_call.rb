r = [Random.new(1), 2][ARGV.size]
p [:before_priv_def, r.to_s.start_with?("#<Random:")]

class Random
  private :to_s
  def to_s = "x"
end
