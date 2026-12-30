# `include A, B` runs B's hooks ahead of including A, also where the statement
# sits in an `if` or a `begin` of a class body.
module A
  def self.included(base) = p([:a, base, base.include?(A), base.include?(B)])
end
module B
  def self.included(base) = p([:b, base, base.include?(A), base.include?(B)])
end
class C
  if ARGV.empty?
    include A, B
  else
    include B
  end
end
p C.ancestors.first(3)
class D
  unless ARGV.size > 5
    begin
      include(A, B)
    end
  end
end
p D.ancestors.first(3)

module Top
  def hi = "Top" + super
end
module Low
  def self.append_features(base)
    p [:append_features, base]
    super
  end
  def hi = "Low"
end
class E
  begin
    include Top, Low
  rescue
    p :rescued
  ensure
    p :ensured
  end
end
p E.new.hi, E.ancestors.first(3)
