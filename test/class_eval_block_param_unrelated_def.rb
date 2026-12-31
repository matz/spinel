# A def in a block that no class_eval gets: the methods the block is given to
# only run it, so a class_eval(&block) elsewhere in the program compiles.
class Base
  def self.helpers(&block)
    class_eval(&block) if block
    self
  end
end

class App < Base
  def run = "app"
  helpers
end

def each_day(&b) = b.call
each_day do
  def tick = 1
end
puts App.new.run, tick

def outer(&b) = inner(&b)
def inner
  return :none unless block_given?
  yield
end
outer { def tock = 2 }
p inner, tock

module Spec
  def self.describe(name, &b)
    puts name
    b.call unless b.nil?
  end
end
Spec.describe("spec") do
  def helper_a = 5
  puts helper_a
end
App.helpers { def late = 3 }
p App.new.late
