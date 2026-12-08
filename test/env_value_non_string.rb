# ENV.value? / has_value? answer nil for a value that is not a String, as
# CRuby's ENV does, where a Hash of the environment answers false; the value
# is still evaluated
ENV["SP_ENV_VALUE_NS"] = "v"
def side
  puts "side"
  :v
end
p ENV.value?(:v), ENV.has_value?(1), ENV.value?(nil), ENV.value?(1.5), ENV.value?(true)
p ENV.value?(side)
p ENV.value?("v"), ENV.value?("nope"), ENV.has_value?("v")
x = ENV.value?(:v)
p x.nil?
e = ENV
p e.has_value?(2), e.value?("v")
def lookup_sym(v) = ENV.value?(v)
p lookup_sym(:v)
def lookup_str(v) = ENV.value?(v)
p lookup_str("v")
p((ENV.value?(1, &2) rescue $!.class))
ints = [1, 2]
p((ENV.value?(*ints) rescue $!.class))
