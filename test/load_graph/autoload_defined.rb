# A presence query after an autoload answers "constant", before and after a read.
autoload :AutoFoo, File.join(__dir__, "autoload_lib")
p defined?(AutoFoo)
puts "before reference"
p AutoFoo
p defined?(AutoFoo)
