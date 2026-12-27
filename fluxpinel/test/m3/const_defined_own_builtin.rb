# const_defined?, const_get and const_source_location without inherit: a
# builtin class is an own constant of Object, and of the class it is in.
class My; end
module Mo; X = 1; end
p Object.const_defined?(:String, false), Object.const_defined?("My", false), Object.const_defined?(:Zork, false)
p My.const_defined?(:String, false), My.const_defined?(:String), Mo.const_defined?(:X, false)
p Object.const_defined?(:ARGV, false), Object.const_defined?(:Comparable, false), Object.const_defined?(:RUBY_VERSION, false), Object.const_defined?(:Math, false), Object.const_defined?("Process::Status", false), Object.const_defined?(:Errno, false), Object.const_defined?(:Set, false), Object.const_defined?(:ArgumentError, false)
p (Object.const_get(:String, false) rescue $!)
p (Object.const_get(:ARGV, false) rescue $!)
p (My.const_get(:String, false) rescue $!)
p (Object.const_get(:Regexp, false) rescue $!)
p Math.const_defined?(:PI, false), Float.const_defined?(:NAN, false), File.const_defined?(:SEPARATOR, false), Comparable.const_defined?(:String, false)
p Object.const_source_location(:String), Process.const_defined?(:Status, false), BasicObject.const_defined?(:String, false)
p Object.const_source_location(:String, false), My.const_source_location(:String, false), Object.const_source_location(:Zork, false)
