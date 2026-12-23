# A kernel's method on Ruby stays beside the builtin constants
# (test/kernel/app.rb). Only make test-host runs this file.

p Ruby.kernel_probe(1), Ruby::VERSION == RUBY_VERSION, Ruby.const_defined?(:ENGINE)
