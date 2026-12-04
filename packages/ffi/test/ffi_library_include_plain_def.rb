# spinel: not-cruby -- CRuby runs it only with the ffi gem, which the gate has not; the .expected is CRuby 4.0 + ffi 1.17.4's answer
# A module that extends FFI::Library keeps its plain instance methods: a
# top-level include brings them to main as any include does, and a bare call
# reaches them rather than the attached-function table. raylib-bindings
# defines such helpers (MatrixToFloat) beside its attaches; a class nested in
# the module and reading an ivar lost them (NoMethodError at the call).
require 'ffi'

module Lib
  extend FFI::Library
  ffi_lib FFI::Library::LIBC
  attach_function :abs, [:int], :int

  def twice(x) = abs(x) * 2
  def Shout(s) = s.upcase + "!"

  class Holder
    def initialize
      @items = []
    end

    def add(x) = @items << x
    def size = @items.size
  end
end

include Lib

puts twice(-3)
puts Shout("hi")
puts abs(-9)

class User
  def go = [1, -2].map { |v| twice(v) }
end
p User.new.go

h = Lib::Holder.new
h.add(1)
h.add(2)
puts h.size
