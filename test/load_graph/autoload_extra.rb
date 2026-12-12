# The other constants and globals the file defines are there once the
# registered constant has been read.
autoload :AutoFoo, File.join(__dir__, "autoload_lib")
p AutoFoo.five
p defined?(AutoExtra)
p AutoExtra
p defined?($el4_autoload_marker)
