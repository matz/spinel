# load, require and require_relative of a class or module, called with no receiver
class A
  def self.load(x) = [:load, x]
  def self.require(x) = [:require, x]
  def self.require_relative(x) = [:rr, x]
  def self.autoload(*x) = [:al, x]
  def self.go = [load("a"), require("b"), require_relative("c")]
  p load("x"), require("y"), require_relative("z")
end
class B < A
  p load("x"), go
end
p A.go, B.go
module M
  def load(x) = [:mload, x]
  def require(x) = [:mreq, x]
end
class C; extend M; p load("q"), require("r"); def self.z = load("s"); end
p C.z
class D
  include M
  def t = [load("u"), require("v")]
end
p D.new.t
o = Object.new
def o.load(x) = [:s, x]
def o.w = load("k")
p o.w
class << o; def require(x) = [:sr, x]; end
p o.instance_eval { require("m") }
class E; class << self; private def load(x) = [:priv, x]; end; p load("n"); end
class F; def self.method_missing(n, *a) = [n, a]; p((begin; load("/nope.rb"); rescue LoadError; "LE"; end)); end
class G; class << self; def load(x) = super; end; p((begin; load("/nope.rb"); rescue LoadError; "LE"; end)); end
# a super in a require_relative of the class goes to Kernel's, by the file that holds the super
require "tmpdir"
Dir.mktmpdir do |dir|
  Dir.mkdir(File.join(dir, "sub"))
  %w[one sub/one sub/two].each { |f| File.write(File.join(dir, "#{f}.rb"), "puts \"#{f}\"
") }
  File.write(File.join(dir, "sub/hook.rb"), "module Hook; def require_relative(x) = (puts 'hook'; super); end
class Based; def self.require_relative(x) = super; end
")
  File.write(File.join(dir, "main.rb"), <<~RUBY)
    require_relative "sub/hook"
    class Own
      def self.require_relative(x) = super
      def self.go = require_relative("one")
      p require_relative("one"), go
    end
    class Pre; class << self; prepend Hook; end; p require_relative("two"); end
    class Under < Based; p require_relative("one"); end
    class Inst; def require_relative(*a) = super; def go = require_relative("one"); end
    p Inst.new.go
    class Bad; def self.require_relative(*) = super(); end
    begin
      Bad.require_relative(1)
    rescue ArgumentError => e
      puts e.message
    end
    class Bare < BasicObject; def require_relative(x) = super; end
    begin
      Bare.new.require_relative("one")
    rescue NoMethodError
      puts "none"
    end
  RUBY
  load File.join(dir, "main.rb")
end
