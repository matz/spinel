# frozen_string_literal: true
# Regression test for cf_node refactoring:
# - multi-includer module ivar operator write (`@x += d`)
# - cvar, gvar, constant, and constant-path plain / ||= / &&= / += writes & reads
# - yield with splat/many args, multi-value return, break & next, explicit & bare super

class Res
  attr_reader :v
  def initialize(v)
    @v = v
  end
  def show
    "res:#{@v}"
  end
end

class Acc
  def initialize(n)
    @n = n
  end
  def +(other)
    Res.new(@n + other)
  end
end

module Bumper
  def bump(d)
    @x += d
  end
end

class Alpha
  include Bumper
  attr_reader :x
  def initialize
    @x = 10
  end
end

class Beta
  include Bumper
  attr_reader :x
  def initialize
    @x = Acc.new(20)
  end
end

class CvarHolder
  @@cv = nil
  @@cnt = 1
  def self.run
    @@cv ||= Res.new(3)
    @@cv &&= Res.new(4)
    @@cnt += 5
    "#{@@cv.show},#{@@cnt}"
  end
end

$gv_obj = nil
$gv_num = 10
$gv_obj ||= Res.new(5)
$gv_obj &&= Res.new(6)
$gv_num += 7

module NS
  BASE = Res.new(1)
  VAL ||= Res.new(7)
  VAL &&= Res.new(8)
  CNT = 2
end
NS::PATH_W = Res.new(9)
NS::PATH_OR ||= Res.new(10)
NS::PATH_OR &&= Res.new(11)

class Base
  def make(x)
    Res.new(x)
  end
  def fwd(x)
    Res.new(x * 2)
  end
end

class Child < Base
  def make(x)
    super(x + 1)
  end
  def fwd(x)
    super
  end
end

def spread_yield(*items)
  yield(*items)
end

def multi_ret(flag)
  return Res.new(1), Res.new(2) if flag
  [Res.new(3), Res.new(4)]
end

a = Alpha.new
a.bump(5)
b = Beta.new
b.bump(6)
puts "#{a.x} #{b.x.show}"
puts CvarHolder.run
puts "#{$gv_obj.show},#{$gv_num}"
puts "#{NS::BASE.show},#{NS::VAL.show},#{NS::PATH_W.show},#{NS::PATH_OR.show},#{NS::CNT}"
puts "#{Child.new.make(9).show},#{Child.new.fwd(9).show}"

got = spread_yield(Res.new(11), Res.new(12), Res.new(13), Res.new(14), Res.new(15)) do |p1, p2, p3, p4, p5|
  "#{p1.show},#{p5.show}"
end
puts got

r1, r2 = multi_ret(true)
puts "#{r1.show},#{r2.show}"

mapped = [1, 2, 3].map do |i|
  next Res.new(i * 100) if i == 2
  Res.new(i)
end
puts mapped.map(&:show).join(",")

brk = [1, 2, 3].each do |i|
  break Res.new(i * 10) if i == 2
end
puts brk.show
