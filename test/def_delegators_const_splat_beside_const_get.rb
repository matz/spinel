# def_delegators with the names in a constant, `def_delegators :@io, *NAMES`,
# in a program that also calls const_get or const_set with a computed name
# (Active Support's constantize). The names are read when def_delegators runs,
# right after the constant's write, so no reflection elsewhere can change them.
require "forwardable"

class Stream
  extend Forwardable
  REQUIRED = [
    :read, :<<,
    :closed?
  ]
  def_delegators :@io, *REQUIRED

  NAMES = %i[size first].freeze
  def helper = :h
  def_delegators :@arr, *NAMES

  def initialize(io, arr) = (@io = io; @arr = arr)
end

class IOish
  def read = "r"
  def <<(s) = self
  def closed? = false
end

def constantize(name) = Object.const_get(name)
def redefine(name, value) = Stream.const_set(name, value)

s = Stream.new(IOish.new, [7, 8])
p s.read, s.closed?, (s << "x").class
p s.size, s.first
p constantize("IOish").new.read, constantize(["Stream"].join).name
