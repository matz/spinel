class Random
  private :to_s
  def to_s = "x"
end

r = [Random.new(1), 2][ARGV.size]
p [:same_priv_before_def, r.to_s]
