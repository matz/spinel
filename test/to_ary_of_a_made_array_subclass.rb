# A class that Class.new makes of Array keeps Array#to_ary when it takes both
# missing-method hooks from a module. No other class here is an Array's.
module Hooks
  def method_missing(n, *) = n == :to_ary ? [7, 8] : super
  def respond_to_missing?(n, all = false) = n == :to_ary
end
Made = Class.new(Array) { include Hooks }
k = Made.new
k << 1 << 2
a, b = k
p k.to_ary, k.method(:to_ary).call, k.then(&:to_ary), a, b
