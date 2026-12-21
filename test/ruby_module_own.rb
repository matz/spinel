# a program's own Ruby, made by assignment, has none of the builtin constants
Ruby = Struct.new(:a)

p Ruby.new(1).a, Ruby.constants, defined?(Ruby::ENGINE), Ruby.const_defined?(:VERSION)
begin
  Ruby.nope
rescue NoMethodError => e
  puts e.class
end
