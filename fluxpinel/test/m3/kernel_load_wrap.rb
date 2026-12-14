# Kernel.send(:require), send(:load), load with a wrap, and an alias of
# require_relative

require "tmpdir"
require "fileutils"

dir = Dir.mktmpdir("kload")
at_exit { FileUtils.rm_rf(dir) }
File.write(File.join(dir, "ka.rb"), "$loaded << :ka\n")
File.write(File.join(dir, "kb.rb"), "$loaded << :kb\n")
File.write(File.join(dir, "wrapped.rb"), <<~RUBY)
  WRAPPED_CONST = 42
  def wrapped_helper = :helper
  $loaded << [:wrapped, wrapped_helper, WRAPPED_CONST, self.class]
  $wrap_const = Module.nesting.length
RUBY
$loaded = []
$LOAD_PATH.unshift(dir)

p Kernel.send(:require, "ka"), Kernel.send(:require, "ka")
p send(:require, "kb"), send(:require, "kb")
p Kernel.send(:load, File.join(dir, "ka.rb"))
p Kernel.public_send(:load, File.join(dir, "ka.rb"), false)
p $loaded

# load with a wrap
$loaded.clear
p load(File.join(dir, "wrapped.rb"), true)
p $loaded
p defined?(WRAPPED_CONST), respond_to?(:wrapped_helper, true)
mod = Module.new
p load(File.join(dir, "wrapped.rb"), mod)
p mod.const_defined?(:WRAPPED_CONST), defined?(WRAPPED_CONST)
p $wrap_const

# an alias of require_relative reads from the file of the call
File.write(File.join(dir, "rel.rb"), "$loaded << :rel\n")
File.write(File.join(dir, "caller.rb"), <<~RUBY)
  module Kernel
    alias_method :orig_req_rel, :require_relative
  end
  p orig_req_rel("rel")
  p orig_req_rel("rel")
RUBY
$loaded.clear
load File.join(dir, "caller.rb")
p $loaded

# inside a wrapped file: self is main, a plain load keeps the wrap, and
# include and public act on the wrap module
module IncM
  def inc_m = :inc_m
end
File.write(File.join(dir, "inner.rb"), "INNER = 1\n")
File.write(File.join(dir, "outer.rb"), <<~RUBY)
  $self_text = [self.to_s, self.inspect, to_s == "main"]
  include IncM
  public def pubdef = :pub
  def privdef = :priv
  load #{File.join(dir, "inner.rb").inspect}
RUBY
w = Module.new
load File.join(dir, "outer.rb"), w
p $self_text
p w.include?(IncM), w.public_instance_methods(false), w.private_instance_methods(false).sort
p w.const_defined?(:INNER, false), Object.const_defined?(:INNER)
# the file reads main's instance variables, and assigns its own
@seen = 1
@text = +"x"
File.write(File.join(dir, "ivars.rb"), "$ivars = [@seen, @text.dup]\n@seen = 2\n@text << 'y'\n@more = 3\n")
load File.join(dir, "ivars.rb"), true
p $ivars, @seen, @text, instance_variables.include?(:@more)
