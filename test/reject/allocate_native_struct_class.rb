# Class#allocate on a class whose instances are a native struct (a package's
# native_struct class, StringScanner): refused at compile time, naming the
# form; the C it named had no pool. StringIO defines its own.
require "strscan"
s = StringScanner.allocate
s.send(:initialize, "example")
p s.rest
