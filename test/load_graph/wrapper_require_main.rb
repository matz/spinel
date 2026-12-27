# a require in a method that takes the path loads the files the program's calls name: through a wrapper of it, a
# path built from the parameter, a conditional, a word loop, and a missing file raises LoadError
module Parts
  def self.part(n) = load_it("wrapper_part_#{n}")
  def self.load_it(name)
    file = "#{name}.rb"
    require_relative file
  end
  def self.plain(kind, name)
    require File.join(__dir__, name)
    kind
  rescue LoadError
    :missing
  end
  def self.pick(k)
    name = if k == 1 then "wrapper_part_d" else "wrapper_part_e" end
    require_relative name
  end
end
class Other   # (a method of the wrapper's name that loads nothing)
  def load_it(name) = "other #{name}"
end

def early = WrapPartA.hi
puts "start"
p Parts.part("a")
p early, Parts.part("a")
p Parts.plain(:one, "wrapper_part_b"), WrapPartB.hi
p Parts.plain(:two, "wrapper_no_such_part")
p Parts.pick(1), WrapPartD.hi, defined?(WrapPartE)
p Parts.pick(2), WrapPartE.hi, Parts.pick(1)
%w[wrapper_part_c wrapper_part_a].each { |n| p Parts.load_it(n) }
p WrapPartC.hi
p Other.new.load_it("wrapper_part_f"), defined?(WrapPartF)
p require_relative("wrapper_part_b")
