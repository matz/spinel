# A program that requires "erb/compiler" and compiles no template builds,
# and the package's ERB renders as it does without the require.
require "erb"
require "erb/compiler"

puts ERB.new("a <%= x %>").result_with_hash(x: 1)
puts ERB::Util.html_escape("<")
