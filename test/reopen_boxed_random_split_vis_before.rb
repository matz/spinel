r0 = [Random.new(1), 2][ARGV.size]
p [:before, r0.to_s.start_with?("#<Random:")]

begin
  class Other
    private :missing
  end
rescue NameError
  p [:missing, :name_error]
end

begin
  class OtherSingleton
    def self.missing_sg = 1
    private :missing_sg
  end
rescue NameError
  p [:missing_sg, :name_error]
end

class Random
  def to_s = "x"
  private :to_s
end

class Random
  public :to_s
end
