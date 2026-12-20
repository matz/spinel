# const_defined? (and const_get) on a constant no code defines raise the
# NameError for the receiver, before the name is looked at, whether the
# name is a literal or only known at run time.
def try
  p yield
rescue NameError => e
  puts e.message
end
try { M.const_defined?(:Foo) }
try { M.const_defined?("Foo") }
try { M.const_get(:Foo) }
s = "name"
try { M.const_defined?(s) }
t = "Foo"
try { M.const_defined?(t) }
try { M.const_get(t) }
f = ARGV.empty?
try { M.const_defined?(:Foo, f) }
try { M::N.const_defined?(:Foo) }
module K; Foo = 1; end
p K.const_defined?(:Foo), K.const_defined?(:Bar), K.const_defined?(t)
try { K.const_defined?(s) }
