# After an undef_method by a name the run gives, respond_to? (by a literal
# name or a name the run gives), a literal method_defined? and its kin, and
# instance_methods answer as the class's methods now are: the method is
# gone in the class the undef ran on and below, and still there above it.
class Base
  def self.drop(name) = undef_method(name)
  def alpha = 1
  def beta = 2
end
class Kid < Base
end
b = Base.new
k = Kid.new
names = [:alpha, "beta"]
p k.respond_to?(:alpha), b.respond_to?(:alpha)
Kid.drop(names[0])
p k.respond_to?(:alpha), b.respond_to?(:alpha)
if k.respond_to?(:alpha)
  puts "kid answers alpha"
else
  puts "kid lost alpha"
end
m = names[0]
p [b, k].map { |x| x.respond_to?(m) }
p Kid.instance_methods(false).sort, Base.instance_methods(false).sort
p Kid.public_method_defined?(:alpha), Base.method_defined?(:alpha)
p Kid.method_defined?(:alpha, true), Kid.method_defined?(:alpha, false)
Base.drop(names[1])
p Base.instance_methods(false).sort, Kid.method_defined?(:beta)
p [b, k].map { |x| x.respond_to?(:beta) }

# An unknown String leaves the edit log alone. Look up both existing
# entries and fresh names after the edits above.
flag = ARGV.empty?
p Kid.method_defined?(+"alpha", flag)
p Base.method_defined?(+"alpha", flag)
p Base.method_defined?(+"beta", flag)
20.times { |i| raise if Kid.method_defined?("missing_#{i}", flag) }
