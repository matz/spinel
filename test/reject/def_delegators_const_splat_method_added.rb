# def_delegators with the names in a constant and only a def between the
# constant's write and it: the def runs method_added, which here adds a
# name, so the names def_delegators reads are not the literal's. The splat
# is refused where it is written, as one the names may differ from.
require "forwardable"

class Stream
  extend Forwardable
  NAMES = [:size]
  def self.method_added(name)
    NAMES << :first if name == :helper
  end
  def helper = :h
  def_delegators :@arr, *NAMES
  def initialize(arr) = @arr = arr
end

s = Stream.new([7, 8])
p s.size, s.first
