module M
  def m = 1
end
class A
  extend M
end
class B < A
  class << self
    alias n m
  end
end
unless ARGV.size > 99
  module M
    def m = 2
  end
end
p B.n, B.m

class K
  def v = :first
  alias w v
end
class K
  def v = :second if ARGV.empty?
end
p K.new.w, K.new.v

class L
  def v = :first if ARGV.empty?
  alias w v
end
class L
  def v = :second if ARGV.empty?
end
p L.new.w, L.new.v

class Q
  def v = :first
end
class Q
  def v = :second if ARGV.empty?
  alias w v
end
p Q.new.w, Q.new.v
