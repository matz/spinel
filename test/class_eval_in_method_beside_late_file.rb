module Engine
  def self.name_of(x) = "first #{x}"
end
class Part
  def label = "part"
end

def load_more = require_relative("class_eval_in_method_beside_late_file_lib/more")

def replace
  Engine.module_eval do
    def self.name_of(x) = "second #{x}"
  end
  Part.class_eval do
    def label = "part again"
  end
end

def report
  p Engine.name_of(1), Part.new.label
  p Engine.respond_to?(:extra), Part.new.respond_to?(:extra)
  p Engine.extra
rescue NoMethodError => e
  puts e.message
end

report
load_more
report
replace
report
