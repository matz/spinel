# A class of the program that a file of plugins/ uses.
class Counter
  @@made = 0
  def self.made = @@made

  def initialize(step)
    @step = step
    @@made += 1
  end

  def after(n) = n + @step
end
