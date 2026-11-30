# A public_send that self's lookup finds only a private method for raises
# CRuby's NoMethodError, naming the self it runs on: a top-level def, a
# Kernel function and a class's private method, from a superclass's
# method, a module's method and an instance_exec block; a reopened
# Kernel's private method from a class method.
def helper(x) = [:top, x]
module Kernel
  private def kpriv = :kpriv
end

class P
  def initialize = (@iv = :iv)
  def via_top = public_send(:helper, 1)
  def via_kernel = public_send(:sleep, 0)
  def via_own = public_send(:secret)
  def direct = helper(2)

  private

  def secret = :secret
end
class A < P
end

module M
  def from_module = public_send(:helper, 3)
end
class B
  include M
end
class C
  include M
end

[P.new, A.new].each do |o|
  begin
    p o.via_top
  rescue NoMethodError => e
    p e.message
  end
  begin
    p o.via_kernel
  rescue NoMethodError => e
    p e.message
  end
  begin
    p o.via_own
  rescue NoMethodError => e
    p e.message
  end
  p o.direct
end
[B.new, C.new].each do |o|
  begin
    p o.from_module
  rescue NoMethodError => e
    p e.message
  end
end
begin
  p(A.new.instance_exec(1) { |x| public_send(:respond_to_missing?, :x, false) })
rescue NoMethodError => e
  p e.message
end
begin
  p(B.new.instance_exec(1) { |x| public_send(:respond_to_missing?, :x, false) })
rescue NoMethodError => e
  p e.message
end
class K
  def self.c1 = self.kpriv
  def self.c2 = public_send(:kpriv)
end
p K.c1
begin
  p K.c2
rescue NoMethodError => e
  p e.message
end

# the raise's text holds the method's name as it is: a `%` in it, and a name
# longer than a fixed buffer
class Op
  private def %(x) = 1
  private def a_method_name_long_enough_to_pass_the_ninety_six_bytes_of_a_buffer = 2
  def t = public_send(:%, 2)
  def u = public_send(:a_method_name_long_enough_to_pass_the_ninety_six_bytes_of_a_buffer)
end
p((Op.new.t rescue $!.message))
p((Op.new.u rescue $!.message))

# an accessor made private is private to public_send; a Kernel function a
# class makes public is public to it
class PsTok
  attr_reader :token
  private :token
  def initialize = (@token = 1)
end
p((PsTok.new.instance_eval { public_send(:token) } rescue $!.class))
class PsFmt
  public :format
  def go = public_send(:format, "%s", "ok")
end
p PsFmt.new.go
