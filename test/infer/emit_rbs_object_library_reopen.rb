# --emit-rbs writes a top-level def where only a library reopens Object (or
# Kernel, whose defs Object holds), as json does.
require 'json'
def fetch(id) = "#{id}x"
p fetch(1)
