# Class#allocate on a class whose instances are a native struct (a package's
# native_struct class, StringIO): refused at compile time, naming the form; the
# C it named had no pool. ruby/spec builds a StringIO this way.
require "stringio"
io = StringIO.allocate
io.send(:initialize, +"example", "r")
p io.read
