require "stringio"
# a copy of a boxed value is not refused for a StringIO subclass in the program
class X1 < StringIO; def initialize_copy(o); @n = 1; super; end; end
def cp(v) = v.dup
p cp({a: 1}), cp("s")
def deep(o) = o.is_a?(Hash) ? o.transform_values { |v| deep(v) } : o.dup
p deep({a: {b: "c"}, d: [1]})
p({x: "y"}.transform_values(&:dup))
class NoCopy < StringIO; def initialize_copy(o) = raise(TypeError, "no"); end
class Opt < StringIO; def initialize_copy(o, x = 1) = super(o); end
module Hk; def initialize_copy(o); @m = 1; end; end
class Plain; include Hk; attr_reader :m; end
class Good < StringIO; def initialize_copy(o); super; $stdout.puts "good"; end; end
p Plain.new.dup.m, Good.new(+"g").dup.read
p [Plain.new, Good.new(+"h")].map(&:dup).size
x = X1.new(+"abc"); n = NoCopy.new(+"q"); o = Opt.new(+"r")
p x.read, n.read, o.read
