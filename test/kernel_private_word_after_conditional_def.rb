# A `private :name` in a later reopening of Kernel closes a method whose
# name Kernel also defines under a condition that does not run.
module Kernel
  public def puts(*a) = $stdout.write("mine ", a.join(","), "\n")
  def puts(a0 = nil) = [[1]] unless ARGV.size < 100
  def kzap(*a) = :zap
  def kzap(a0 = nil) = 2 unless ARGV.size < 100
end
module Kernel
  private :puts, :kzap
end
begin
  Object.new.puts "h"
rescue NoMethodError => e
  p e.name
end
begin
  Object.new.kzap
rescue NoMethodError => e
  p e.name
end
p Object.new.send(:kzap)
puts "x"
