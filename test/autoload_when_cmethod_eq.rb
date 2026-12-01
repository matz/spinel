$loaded = []
$calls = []

autoload :Matcher1, File.expand_path("autoload_when_cmethod_eq/matcher1", __dir__)
autoload :Matcher2, File.expand_path("autoload_when_cmethod_eq/matcher2", __dir__)
autoload :Matcher3, File.expand_path("autoload_when_cmethod_eq/matcher3", __dir__)
autoload :Matcher4, File.expand_path("autoload_when_cmethod_eq/matcher4", __dir__)

module Ns
  autoload :Matcher5, File.expand_path("autoload_when_cmethod_eq/matcher5", __dir__)
end

# 1. Statement case triggers autoload before Matcher1.===
case :hit1
when Matcher1
  puts "stmt: matched"
else
  puts "stmt: missed"
end

# 2. Expression case triggers autoload before Matcher2.===
res = case :hit2
when Matcher2
  "expr: matched"
else
  "expr: missed"
end
puts res

# 3. Short-circuit: earlier condition matches, so Matcher3 is not autoloaded
case :short
when :short, Matcher3
  puts "short: matched"
end

# 4. Pattern match triggers autoload once
case :pat4
in Matcher4
  puts "pat: matched"
else
  puts "pat: missed"
end

# 5. Nested constant path in when
case :hit5
when Ns::Matcher5
  puts "nested: matched"
else
  puts "nested: missed"
end

p $loaded
p $calls
