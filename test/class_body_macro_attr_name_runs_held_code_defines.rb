# A class-body macro whose hook passes a Hash to a method that calls
# `h[k]`, where the program aliases `[]` and the Hash's default proc
# redefines the method the macro reads, reads the method the proc made.
# The load record's answer for `h[k]` is what the stored code may do,
# which here is to define, and the macro's run follows the proc.
module Macros
  def attribute(name)
    declare(name)
    define_method(name) { "#{name}!" }
  end
end

class Stat
  def get(k) = k
  alias [] get
end

class Base
  def self.sfx = :a
end
H = Hash.new { |h, k| def Base.sfx = :b }

class Post
  extend Macros
  def self.look(h, k) = h[k]
  def self.declare(name) = (@names ||= []) << (look(H, name); :"#{name}_#{Base.sfx}")
  def self.names = @names
  attribute :title
end

p Post.new.title, Post.names, Stat.new[1]
