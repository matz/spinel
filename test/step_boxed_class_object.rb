class CustomStep
  def self.step(to:, by:) = [to, by]
end

def steps(value)
  value.step(to: 5, by: 2).to_a
end

p steps(CustomStep), steps(1)
