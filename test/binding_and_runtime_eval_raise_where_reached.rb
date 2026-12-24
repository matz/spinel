# A Binding, and an eval of a String read at run time, raise
# NotImplementedError where the call runs, so a program that only names one
# builds. Each such line raises NotImplementedError in CRuby too.
def held
  yield
rescue NotImplementedError
  puts "held"
end

def stop = raise(NotImplementedError)

module Loader
  def self.load_rb(name) = eval(File.read(name), binding, name)
  def self.load_text(src) = Kernel.eval(src)
  def self.load_yml(name) = "yml #{name}"
end

class Own
  def binding = :own
  def call = binding
end

def scope
  x = 3
  binding.local_variable_get(:x)
end

def text = (print "text "; "raise NotImplementedError")
def file = (print "file "; "f")

puts Loader.load_yml("en")
p Own.new.call
p scope
p defined?(binding), respond_to?(:binding, true)

held { binding.tap { stop } }
held { Kernel.binding.tap { stop } }
held { proc {}.binding.tap { stop } }
held { Loader.load_text("raise NotImplementedError") }
held { eval(text, nil, file) }

begin
  Loader.load_rb("/no/such/file")
rescue Errno::ENOENT
  puts "missing"
end

# `&.` answers nil for a nil receiver, typed or boxed
def of(prc) = prc&.binding
p of(nil)
p [nil, proc {}][ARGV.size]&.binding
held { of(proc {}).tap { stop } }
held { [proc {}, 1][ARGV.size].binding.tap { stop } }
begin
  [1, proc {}][ARGV.size].binding
rescue NoMethodError => e
  puts e.message
end

# a `&expr` runs after the positional operands
held { eval(text, &(print("block "); nil)) }
held { binding(&(print("own "); nil)).tap { stop } }
held { Kernel.eval(text, &(print("module "); nil)) }
held { proc {}.binding(&(print("proc "); nil)).tap { stop } }
p [Own.new, proc {}][ARGV.size].binding
