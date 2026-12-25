# `next` in a class_eval block skips the definitions after it.
F = ARGV.size > 5
T = ARGV.empty?

class C
  self.class_eval do
    def b = :b
    next if T
    def skipped_next = 1
  end
  class_eval do
    next unless T
    attr_reader :kept
    next if F
    def also_kept = 2
  end
end

class D; end
D.class_eval do
  next if (puts("condition"); T)
  def skipped_on_constant = 1
end

p C.new.b, C.new.kept, C.new.also_kept
p C.method_defined?(:skipped_next), C.new.respond_to?(:skipped_next)
begin
  p C.new.skipped_next
rescue NoMethodError => e
  p e.name
end
begin
  p D.new.skipped_on_constant
rescue NoMethodError => e
  p e.name
end

# A question by a run-time name to a new object of a class that no
# `next`-guarded block can reach still runs.
class Other
  def a = 1
end
p %w[a zz].map { |n| Other.new.respond_to?(n) }
p %w[a zz].map { |n| [1].respond_to?(n) }
class Broken
  class_eval do
    break if ARGV.size > 5
    def m1 = 1
  end
end
p %w[m1 zz].map { |n| Broken.new.respond_to?(n) }
p Broken.instance_method(:m1).name
